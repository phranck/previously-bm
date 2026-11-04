/**
 * @file infoframe.cpp
 * @brief The AVI InfoFrame and the packet RAM's layout: see `infoframe.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/hdmi/infoframe.hpp"

#include "core/hdmi/checksum.hpp"

#include <algorithm>

namespace kms {

namespace {

// Every InfoFrame: the header's type, version and payload length, then the
// checksum and the payload bytes PB1 on.
constexpr std::size_t kTypeByte = 0;      ///< The header's type byte: byte `0`.
constexpr std::size_t kVersionByte = 1;   ///< The header's version byte: byte `1`.
constexpr std::size_t kLengthByte = 2;    ///< The header's payload length byte: byte `2`.
constexpr std::size_t kChecksumByte = 3;  ///< The checksum: byte `3`, set last.
constexpr std::size_t kPb1 = 4;           ///< Payload byte 1: byte `4`.
constexpr std::size_t kPb2 = 5;           ///< Payload byte 2: byte `5`.
constexpr std::size_t kPb3 = 6;           ///< Payload byte 3: byte `6`.
constexpr std::size_t kPb4 = 7;           ///< Payload byte 4, the AVI frame's VIC: byte `7`.
constexpr std::uint8_t kAviVersion = 2;        ///< The AVI frame's version: `2`.
constexpr std::uint8_t kAviPayloadLength = 13; ///< Its payload's bytes: `13`.
constexpr std::uint8_t kAudioVersion = 1;        ///< The audio frame's version: `1`.
constexpr std::uint8_t kAudioPayloadLength = 10; ///< Its payload's bytes: `10`.
/// The audio frame's PB1, the channels less one: `1`, two channels. The
/// HDMI sound sets up two (`MaiConfigTwoChannels`, in
/// `Pi4HdmiSound::RunHdmi`).
constexpr std::uint8_t kAudioTwoChannels = 1;
/// The AVI frame's PB1: Y = `0` (RGB) in bits `6` and `5`, A0 = `1` (active
/// format present) in bit `4`, no bars, S = `0`. Only bit `4` is set:
/// `0x10`.
constexpr unsigned kAviActiveFormatPresent = 1U << 4U;
/// PB2: M, the picture's aspect, in bits `5` and `4`; the shift up to it,
/// `4`.
constexpr unsigned kAviPictureAspectShift = 4;
/// M for no data: `0`, for a mode without a VIC, as Linux's
/// `drm_hdmi_avi_infoframe_from_display_mode()` leaves it.
constexpr unsigned kAviPictureAspectNone = 0;
/// M for 16:9: `2`, for a mode with a VIC, since every CTA mode in
/// `video_modes.cpp` is 16:9.
constexpr unsigned kAviPictureAspect16x9 = 2;
/// PB2: R in bits `3` to `0`: `8`, the active format the same as the
/// picture.
constexpr unsigned kAviActiveFormatAsPicture = 8;
/// PB3: Q, the RGB range, in bits `3` and `2`; the shift up to it, `2`.
constexpr unsigned kAviQuantizationShift = 2;
/// Q for the limited range: `1`. The HDMI core sends an HDMI sink limited
/// range RGB (`WriteCscRows` in `boards/raspberry-pi/display/hdmi.cpp`), so
/// the frame says so.
constexpr unsigned kAviQuantizationLimited = 1;

// The packet RAM's layout: 7 bytes in each pair of words, 3 in the first
// and 4 in the second, the first byte in the lowest bits.
constexpr std::size_t kPacketBytes = 28;      ///< The bytes a packet holds: `28`.
constexpr std::size_t kWordsPerPair = 2;      ///< Words in a pair: `2`.
constexpr std::size_t kBytesPerPair = 7;      ///< Bytes in a pair of words: `7`.
constexpr std::size_t kBytesInFirstWord = 3;  ///< Bytes in a pair's first word: `3`.
constexpr unsigned kBitsPerByte = 8;          ///< One byte's shift to the next: `8`.

}  // namespace

AviFrame AviInfoFrame(const Timing &timing) {
  AviFrame frame{};
  frame.at(kTypeByte) = kAviInfoFrameType;
  frame.at(kVersionByte) = kAviVersion;
  frame.at(kLengthByte) = kAviPayloadLength;
  frame.at(kPb1) = kAviActiveFormatPresent;
  const unsigned aspect = timing.vic != 0 ? kAviPictureAspect16x9 : kAviPictureAspectNone;
  frame.at(kPb2) = static_cast<std::uint8_t>((aspect << kAviPictureAspectShift) | kAviActiveFormatAsPicture);
  frame.at(kPb3) = kAviQuantizationLimited << kAviQuantizationShift;
  frame.at(kPb4) = timing.vic;
  frame.at(kChecksumByte) = ChecksumFor(frame);
  return frame;
}

AudioFrame AudioInfoFrame() {
  AudioFrame frame{};
  frame.at(kTypeByte) = kAudioInfoFrameType;
  frame.at(kVersionByte) = kAudioVersion;
  frame.at(kLengthByte) = kAudioPayloadLength;
  frame.at(kPb1) = kAudioTwoChannels;
  frame.at(kChecksumByte) = ChecksumFor(frame);
  return frame;
}

PacketWords PacketRamWords(std::span<const std::uint8_t> frame) {
  std::array<std::uint8_t, kPacketBytes> bytes{};
  const std::span<const std::uint8_t> used = frame.first(std::min(frame.size(), bytes.size()));
  std::copy(used.begin(), used.end(), bytes.begin());
  // `count` bytes from `first` on, the first in the lowest bits.
  const auto little_endian = [&bytes](std::size_t first, std::size_t count) {
    std::uint32_t word = 0;
    for (std::size_t index = 0; index < count; index++) {
      word |= static_cast<std::uint32_t>(bytes.at(first + index)) << (kBitsPerByte * index);
    }
    return word;
  };
  PacketWords words{};
  for (std::size_t pair = 0; pair < kPacketBytes / kBytesPerPair; pair++) {
    const std::size_t first = pair * kBytesPerPair;
    const std::size_t word = pair * kWordsPerPair;
    words.at(word) = little_endian(first, kBytesInFirstWord);
    words.at(word + 1) = little_endian(first + kBytesInFirstWord, kBytesPerPair - kBytesInFirstWord);
  }
  return words;
}

}  // namespace kms
