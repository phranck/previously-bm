/**
 * @file rip_family.cpp
 * @brief The address family in SLiRP's RIP packets: see `rip_family.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/network/rip_family.hpp"

#include "core/memory/span_at.hpp"

#include <cstddef>

namespace prvsly {

namespace {

/// An Ethernet frame's header: `14` bytes.
constexpr std::size_t kEthernetHeader = 14;
/// Where its type is: byte `12`.
constexpr std::size_t kEtherTypeAt = 12;
/// The type of IPv4: `0x0800`; a frame of any other type is left alone.
constexpr unsigned kEtherTypeIpv4 = 0x0800;
/// The shortest IPv4 header: `20` bytes; a shorter one is left alone.
constexpr std::size_t kIpHeaderMin = 20;
/// Where an IPv4 packet's total length is: byte `2`.
constexpr std::size_t kIpLengthAt = 2;
/// Where its protocol is: byte `9`.
constexpr std::size_t kIpProtocolAt = 9;
/// UDP's protocol number: `17`; a packet of any other protocol is left
/// alone.
constexpr unsigned kProtocolUdp = 17;
/// Where its source and destination begin: byte `12`.
constexpr std::size_t kIpAddressesAt = 12;
/// Where they end: byte `20`.
constexpr std::size_t kIpAddressesEnd = 20;
/// The header's length, in words, in the first byte's low bits: `0x0F`.
constexpr unsigned kIhlMask = 0x0FU;
/// The bytes of the header's words: `4`.
constexpr std::size_t kWordBytes = 4;
/// A UDP header: `8` bytes.
constexpr std::size_t kUdpHeader = 8;
/// Where its checksum is: byte `6`; `0` there means none, which stays.
constexpr std::size_t kUdpChecksumAt = 6;
/// RIP's port (RFC 2453): `520`, the source port a RIP packet has; a packet
/// from any other port is left alone.
constexpr unsigned kRipPort = 520;
/// RIP's command, version and two zeros: `4` bytes.
constexpr std::size_t kRipHeader = 4;
/// A route's entry, which begins with its family: `20` bytes.
constexpr std::size_t kRipEntry = 20;
/// A byte's bits: `8`.
constexpr unsigned kBitsPerByte = 8;
/// The ones' complement sum's bits: `0xFFFF`.
constexpr std::uint32_t kSixteenBits = 0xFFFFU;
/// The sum's carry, above them: from bit `16`.
constexpr unsigned kSumShift = 16;

/**
 * @brief A 16-bit big endian number.
 * @param bytes The bytes.
 * @param at Where it begins; it and the byte after it are read.
 * @return The number, `0` to `0xFFFF`.
 */
unsigned BigEndian16(std::span<const std::uint8_t> bytes, std::size_t at) {
  return (static_cast<unsigned>(At(bytes, at)) << kBitsPerByte) | At(bytes, at + 1);
}

/**
 * @brief Writes a 16-bit big endian number.
 * @param bytes The bytes.
 * @param at Where it begins; it and the byte after it are written.
 * @param value The number; only its low 16 bits are written.
 */
void WriteBigEndian16(std::span<std::uint8_t> bytes, std::size_t at, unsigned value) {
  At(bytes, at) = static_cast<std::uint8_t>(value >> kBitsPerByte);
  At(bytes, at + 1) = static_cast<std::uint8_t>(value);
}

}  // namespace

std::uint32_t UdpChecksumSum(std::span<const std::uint8_t> packet) {
  const std::size_t header = (At(packet, 0) & kIhlMask) * kWordBytes;
  const std::size_t udp_length = packet.size() - header;
  std::uint32_t sum = 0;
  for (std::size_t at = kIpAddressesAt; at < kIpAddressesEnd; at += 2) {
    sum += BigEndian16(packet, at);
  }
  sum += kProtocolUdp + static_cast<std::uint32_t>(udp_length);
  std::size_t at = 0;
  for (; at + 1 < udp_length; at += 2) {
    sum += BigEndian16(packet, header + at);
  }
  if (at < udp_length) {
    sum += static_cast<std::uint32_t>(At(packet, header + at)) << kBitsPerByte;
  }
  while ((sum >> kSumShift) != 0) {
    sum = (sum & kSixteenBits) + (sum >> kSumShift);
  }
  return sum;
}

void FixRipFamily(std::span<std::uint8_t> frame, unsigned library_family) {
  if (library_family == kRipFamilyInet || frame.size() < kEthernetHeader + kIpHeaderMin + kUdpHeader ||
      BigEndian16(frame, kEtherTypeAt) != kEtherTypeIpv4) {
    return;
  }
  const std::span<std::uint8_t> ip = frame.subspan(kEthernetHeader);
  const std::size_t header = (At(ip, 0) & kIhlMask) * kWordBytes;
  const std::size_t length = BigEndian16(ip, kIpLengthAt);
  if (At(ip, kIpProtocolAt) != kProtocolUdp || header < kIpHeaderMin || length > ip.size() ||
      length < header + kUdpHeader || BigEndian16(ip, header) != kRipPort) {
    return;
  }
  const std::span<std::uint8_t> packet = ip.first(length);
  unsigned changed = 0;
  for (std::size_t entry = header + kUdpHeader + kRipHeader; entry + kRipEntry <= length; entry += kRipEntry) {
    if (BigEndian16(packet, entry) == library_family) {
      WriteBigEndian16(packet, entry, kRipFamilyInet);
      ++changed;
    }
  }
  const std::size_t checksum = header + kUdpChecksumAt;
  if (changed == 0 || BigEndian16(packet, checksum) == 0) {
    return;
  }
  WriteBigEndian16(packet, checksum, 0);
  unsigned sum = ~UdpChecksumSum(packet) & kSixteenBits;
  if (sum == 0) {
    sum = kSixteenBits;  // 0 would say the packet has no checksum
  }
  WriteBigEndian16(packet, checksum, sum);
}

}  // namespace prvsly
