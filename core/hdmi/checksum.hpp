/**
 * @file checksum.hpp
 * @brief The byte checksum EDID blocks and HDMI InfoFrames share.
 *
 * Every EDID block's bytes, and every InfoFrame's, add up to `0` modulo
 * `256`, one byte of each being chosen to make them.
 *
 * Sources: VESA Enhanced EDID 1.4 (the block checksum); CTA-861 (the
 * InfoFrame checksum).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_HDMI_CHECKSUM_HPP_
#define PRVSLY_CORE_HDMI_CHECKSUM_HPP_

#include <cstdint>
#include <span>

namespace kms {

/// The checksummed bytes add up to `0` modulo `256`, a byte's range.
/// `ByteSum()` and `ChecksumFor()` take their sums modulo it, so it decides
/// which EDID blocks `ParseEdid()` accepts (`edid.cpp`) and the checksum
/// byte of each InfoFrame the kernel sends (`infoframe.cpp`).
constexpr unsigned kChecksumModulus = 256;

/**
 * @brief The bytes' sum, modulo `256`.
 *
 * `ParseEdid()` takes an EDID's base block as valid only if its sum is `0`,
 * and leaves out an extension whose sum is not.
 *
 * @param bytes Any bytes, any number of them; none sum to `0`.
 * @return Their sum modulo `256`, from `0` to `255`; `0` for a block whose
 *         checksum is right.
 */
constexpr std::uint8_t ByteSum(std::span<const std::uint8_t> bytes) {
  unsigned sum = 0;
  for (const std::uint8_t byte : bytes) {
    sum = (sum + byte) % kChecksumModulus;
  }
  return static_cast<std::uint8_t>(sum);
}

/**
 * @brief The checksum byte for bytes whose own checksum byte is still `0`.
 *
 * `AviInfoFrame()` and `AudioInfoFrame()` put it into their frame's byte
 * `3` once every other byte is set.
 *
 * @param bytes The bytes, the checksum byte among them as `0`; any number
 *        of them.
 * @return The byte, from `0` to `255`, that makes them add up to `0` modulo
 *         `256`; `0` for bytes that already do.
 */
constexpr std::uint8_t ChecksumFor(std::span<const std::uint8_t> bytes) {
  return static_cast<std::uint8_t>((kChecksumModulus - ByteSum(bytes)) % kChecksumModulus);
}

}  // namespace kms

#endif  // PRVSLY_CORE_HDMI_CHECKSUM_HPP_
