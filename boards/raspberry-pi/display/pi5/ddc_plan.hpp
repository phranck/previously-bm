/**
 * @file ddc_plan.hpp
 * @brief The transfers that read one EDID block over a BCM2712 HDMI port's
 *        DDC bus.
 *
 * Each HDMI port has its own I2C controller for DDC, a Broadcom BSC. It
 * moves at most `kChunkBytes` bytes a transfer, and each transfer says
 * whether it starts with a (repeated) start and ends with a stop. A block
 * read is a write of the block's offset to the EDID's address `0x50`, then
 * a read of `kEdidBlockBytes` bytes from it, cut into transfers; blocks `2`
 * and `3` first write their segment to the segment pointer `0x30`. The DDC
 * reader (`ddc.cpp`) runs the transfers this plans.
 *
 * Sources:
 *  - Linux, `drivers/i2c/busses/i2c-brcmstb.c` (`brcmstb_i2c_xfer()`,
 *    `brcmstb_i2c_xfer_bsc_data()`): the conditions of each transfer, and
 *    the data registers' four bytes, the first in the low byte.
 *  - Linux, `drivers/gpu/drm/drm_edid.c` (`drm_do_probe_ddc_edid()`): the
 *    segment, offset and read messages of a block.
 *  - VESA E-DDC 1.2: the segment pointer at `0x30`, a segment of two blocks.
 *
 * Pure computation, the host tests (`pi5_display_test.cpp`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_DDC_PLAN_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_DDC_PLAN_HPP_

#include "core/bits/bits.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace kms::ddc {

/// `IIC_ENABLE` bit `6`: the transfer starts with a repeated start.
constexpr std::uint32_t CondRestart = Bit(6);
/// `IIC_ENABLE` bit `5`: the transfer sends no start, continuing the one
/// before.
constexpr std::uint32_t CondNoStart = Bit(5);
/// `IIC_ENABLE` bit `4`: the transfer ends without a stop, so the next one
/// continues it.
constexpr std::uint32_t CondNoStop = Bit(4);

/// The bytes one transfer moves: `32`, eight data registers of four bytes.
constexpr std::size_t kChunkBytes = 32;
/// The bytes one data register holds: `4`, the first in its low byte.
constexpr std::size_t kRegisterBytes = 4;

/**
 * @brief One transfer of a block read.
 *
 * `PlanEdidBlockRead()` fills every field in; the defaults are an empty
 * write.
 */
struct Chunk {
  /// The 8-bit address, the 7-bit one shifted up with the read bit below
  /// it: `0x60` for the segment pointer, `0xA0` to write the EDID's offset,
  /// `0xA1` to read it; `0` by default.
  std::uint8_t chip = 0;
  /// `true` for the first transfer of a message, which writes `chip` to the
  /// controller first; `false`, the default, for one that continues it.
  bool send_address = false;
  /// `true` for a read into the block, `false`, the default, for a write of
  /// `write_byte`.
  bool read = false;
  /// The byte a write sends: the segment or the offset; `0` by default.
  std::uint8_t write_byte = 0;
  /// The bytes moved: `1` for a write, `kChunkBytes` for a read; `0` by
  /// default.
  std::size_t bytes = 0;
  /// Where a read's bytes go in the block, from `0` to `96`; `0` by
  /// default.
  std::size_t offset = 0;
  /// The transfer's `CondRestart`, `CondNoStart` and `CondNoStop`; none,
  /// `0`, by default, a plain start and a stop.
  std::uint32_t conditions = 0;
};

/// The most transfers of a block read: `6`, the segment, the offset and
/// four reads.
constexpr std::size_t kChunksMax = 6;

/** @brief The transfers of one block read, in order. */
struct Plan {
  std::array<Chunk, kChunksMax> chunks{};  ///< The transfers; the first `count` hold them.
  /// How many there are: `5` in segment `0`, `6` past it; `0` by default.
  std::size_t count = 0;
};

/**
 * @brief Plans the transfers that read one EDID block.
 * @param block The block's number, from `0`; `kEdidBlocksMax` limits what
 *        the reader asks for, and a segment past `255` is cut to its low
 *        byte.
 * @return Its transfers, as Linux runs them.
 */
Plan PlanEdidBlockRead(std::size_t block);

/**
 * @brief Takes a read's bytes out of one data register.
 * @param word The data register, the first byte in its low byte.
 * @param bytes Where they go: up to `kRegisterBytes`; any past those are
 *        left as they are.
 */
void Unpack(std::uint32_t word, std::span<std::uint8_t> bytes);

}  // namespace kms::ddc

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_DDC_PLAN_HPP_
