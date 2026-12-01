/**
 * @file ddc_plan.cpp
 * @brief The transfers of an EDID block read: see `ddc_plan.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/display/pi5/ddc_plan.hpp"

#include "core/hdmi/edid.hpp"

#include <algorithm>

namespace kms::ddc {

namespace {

/// The E-DDC segment pointer's 8-bit write address: `0x60`, `0x30` shifted
/// up.
constexpr std::uint8_t kSegmentWrite = 0x60;
/// The EDID's 8-bit write address: `0xA0`, `0x50` shifted up.
constexpr std::uint8_t kEdidWrite = 0xA0;
/// The EDID's 8-bit read address: `0xA1`, the write address with the read
/// bit.
constexpr std::uint8_t kEdidRead = 0xA1;
/// The blocks in one E-DDC segment: `2`, of `kEdidBlockBytes` each, so a
/// block's offset in its segment is `0` or `128`.
constexpr std::size_t kBlocksPerSegment = 2;
/// The bits of a byte: `8`, the shift from one byte of a data register to
/// the next.
constexpr unsigned kBitsPerByte = 8;
/// One byte's bits: `0xFF`.
constexpr std::uint32_t kByteMask = 0xFF;

/**
 * @brief Adds a one-byte write that a further message follows.
 * @param plan The plan, the write added after its transfers.
 * @param chip The write's 8-bit address.
 * @param byte The byte written.
 */
void AddWrite(Plan &plan, std::uint8_t chip, std::uint8_t byte) {
  // Not the last message: a restart and no stop, so the read follows on.
  plan.chunks.at(plan.count) = {.chip = chip,
                                .send_address = true,
                                .read = false,
                                .write_byte = byte,
                                .bytes = 1,
                                .offset = 0,
                                .conditions = CondRestart | CondNoStop};
  plan.count++;
}

}  // namespace

Plan PlanEdidBlockRead(std::size_t block) {
  Plan plan;
  const std::size_t segment = block / kBlocksPerSegment;
  if (segment != 0) {
    AddWrite(plan, kSegmentWrite, static_cast<std::uint8_t>(segment & kByteMask));
  }
  AddWrite(plan, kEdidWrite, static_cast<std::uint8_t>((block % kBlocksPerSegment) * kEdidBlockBytes));
  // The last message: the first transfer starts without a stop, those in
  // the middle neither start nor stop, and the last stops.
  for (std::size_t offset = 0; offset < kEdidBlockBytes; offset += kChunkBytes) {
    const bool first = offset == 0;
    const bool last = offset + kChunkBytes >= kEdidBlockBytes;
    std::uint32_t conditions = first ? 0 : CondNoStart;
    if (!last) {
      conditions |= CondNoStop;
    }
    plan.chunks.at(plan.count) = {.chip = kEdidRead,
                                  .send_address = first,
                                  .read = true,
                                  .write_byte = 0,
                                  .bytes = kChunkBytes,
                                  .offset = offset,
                                  .conditions = conditions};
    plan.count++;
  }
  return plan;
}

void Unpack(std::uint32_t word, std::span<std::uint8_t> bytes) {
  const std::size_t count = std::min(bytes.size(), kRegisterBytes);
  for (std::size_t index = 0; index < count; index++) {
    bytes[index] = static_cast<std::uint8_t>((word >> (index * kBitsPerByte)) & kByteMask);
  }
}

}  // namespace kms::ddc
