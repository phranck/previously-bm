/**
 * @file wifi_scan.cpp
 * @brief The Wi-Fi networks in the chip's scan results: see
 *        `wifi_scan.hpp`.
 *
 * The offsets are those of Linux's brcmfmac (`struct brcmf_escan_result_le`
 * and `struct brcmf_bss_info_le` in `fwil_types.h`), whose fields the chip
 * lays out with their natural alignment. Each is a fixed place in the
 * chip's layout, so another value reads another field.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/network/wifi_scan.hpp"

#include "core/memory/span_at.hpp"

#include <algorithm>
#include <string_view>

namespace prvsly {

namespace {

/// Where the message's records start, after its header: byte `12`.
constexpr std::size_t kRecordsOffset = 12;
/// Where the header holds how many records follow, a 16-bit count: byte
/// `10`.
constexpr std::size_t kRecordCountOffset = 10;
/// A whole record's bytes, its fields up to the last: `128`.
constexpr std::size_t kRecordBytes = 128;
/// The shortest message: its header and one whole record, `140` bytes.
/// `AddScanResult()` reads nothing from a shorter one.
constexpr std::size_t kMessageBytesMin = kRecordsOffset + kRecordBytes;
/// Where a record holds its own length, a 32-bit count: byte `4`. A length
/// below `kRecordBytesMin` or past the message's end ends the reading.
constexpr std::size_t kRecordLengthOffset = 4;
/// Where a record holds its 16-bit capability bits: byte `16`.
constexpr std::size_t kCapabilityOffset = 16;
/// Where a record holds its name's length, one byte: byte `18`. A length of
/// `0` leaves the record out, and one above `kSsidBytesMax` is cut to it.
constexpr std::size_t kSsidLengthOffset = 18;
/// Where a record holds its name: byte `19`.
constexpr std::size_t kSsidOffset = 19;
/// Where a record holds its signal, a signed 16-bit dBm: byte `78`.
constexpr std::size_t kSignalOffset = 78;
/// The shortest record: up to and with its signal, `80` bytes. A record or
/// the rest of a message shorter than that ends the reading.
constexpr std::size_t kRecordBytesMin = kSignalOffset + sizeof(std::int16_t);
/// The capability bit of a network that needs a password: `0x0010`. It
/// makes `AccessPoint::secure` `true`.
constexpr unsigned kCapabilityPrivacy = 0x0010U;
/// Bits in a byte: `8`, for the little-endian reads.
constexpr unsigned kBitsPerByte = 8;
/// Bytes in a 16-bit field: `2`.
constexpr std::size_t kHalfWordBytes = 2;

/**
 * @brief A little-endian 16-bit field.
 * @param bytes The bytes.
 * @param offset Where the field starts; it ends within @p bytes.
 * @return Its value, from `0` to `65535`.
 */
unsigned Read16(std::span<const std::uint8_t> bytes, std::size_t offset) {
  return static_cast<unsigned>(At(bytes, offset)) | (static_cast<unsigned>(At(bytes, offset + 1)) << kBitsPerByte);
}

/**
 * @brief A little-endian 32-bit field.
 * @param bytes The bytes.
 * @param offset Where the field starts; it ends within @p bytes.
 * @return Its value, from `0` to `0xFFFFFFFF`.
 */
std::size_t Read32(std::span<const std::uint8_t> bytes, std::size_t offset) {
  return Read16(bytes, offset) | (static_cast<std::size_t>(Read16(bytes, offset + kHalfWordBytes)) << (kHalfWordBytes * kBitsPerByte));
}

/**
 * @brief Adds one record's network to the list, or strengthens its signal.
 * @param record The record's bytes, at least `kRecordBytesMin` of them.
 * @param found The list.
 * @param count How many of @p found hold a network, from `0` to its size.
 * @return How many hold one now: @p count, or one more for a new network
 *         that had room.
 */
std::size_t AddRecord(std::span<const std::uint8_t> record, std::span<AccessPoint> found, std::size_t count) {
  const std::size_t ssid_length = std::min<std::size_t>(At(record, kSsidLengthOffset), kSsidBytesMax);
  if (ssid_length == 0 || kSsidOffset + ssid_length > record.size()) {
    return count;
  }
  const std::span<const std::uint8_t> ssid = record.subspan(kSsidOffset, ssid_length);
  const int signal = static_cast<std::int16_t>(Read16(record, kSignalOffset));
  const std::span<AccessPoint> known = found.first(count);
  const auto same = std::find_if(known.begin(), known.end(), [ssid](const AccessPoint &point) {
    const std::string_view name{point.ssid.data(), point.ssid_length};
    return std::equal(name.begin(), name.end(), ssid.begin(), ssid.end(),
                      [](char one, std::uint8_t other) { return static_cast<std::uint8_t>(one) == other; });
  });
  if (same != known.end()) {
    same->signal = std::max(same->signal, signal);
    return count;
  }
  if (count == found.size()) {
    return count;
  }
  AccessPoint &point = At(found, count);
  std::transform(ssid.begin(), ssid.end(), point.ssid.begin(), [](std::uint8_t byte) { return static_cast<char>(byte); });
  point.ssid_length = ssid_length;
  point.ssid.at(ssid_length) = '\0';
  point.signal = signal;
  point.secure = (Read16(record, kCapabilityOffset) & kCapabilityPrivacy) != 0;
  return count + 1;
}

}  // namespace

std::size_t AddScanResult(std::span<const std::uint8_t> message, std::span<AccessPoint> found, std::size_t count) {
  if (message.size() < kMessageBytesMin) {
    return count;
  }
  const unsigned records = Read16(message, kRecordCountOffset);
  std::size_t offset = kRecordsOffset;
  for (unsigned index = 0; index < records && offset + kRecordBytesMin <= message.size(); ++index) {
    const std::size_t length = Read32(message, offset + kRecordLengthOffset);
    if (length < kRecordBytesMin || length > message.size() - offset) {
      break;
    }
    count = AddRecord(message.subspan(offset, length), found, count);
    offset += length;
  }
  return count;
}

}  // namespace prvsly
