/**
 * @file ddc.cpp
 * @brief Reading an EDID over DDC: see `ddc.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/display/pi5/ddc.hpp"

#include "boards/raspberry-pi/display/mmio.hpp"
#include "boards/raspberry-pi/display/pi5/ddc_plan.hpp"
#include "core/bits/bits.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>

namespace kms {

namespace {

using std::chrono::milliseconds;

// The BSC's registers, from its base.
constexpr std::uint32_t kChipAddress = 0x00;  ///< `CHIP_ADDRESS`, at `0x00`: the 8-bit address.
/// `DATA_IN0`, at `0x04`: the first of eight registers a write sends from.
constexpr std::uint32_t kDataIn = 0x04;
/// `CNT_REG`, at `0x24`: the bytes a transfer moves.
constexpr std::uint32_t kCount = 0x24;
/// `CTL_REG`, at `0x28`: direction, bus speed and interrupt.
constexpr std::uint32_t kControl = 0x28;
/// `IIC_ENABLE`, at `0x2C`: starts a transfer, holds its conditions and
/// reports its end.
constexpr std::uint32_t kEnable = 0x2C;
/// `DATA_OUT0`, at `0x30`: the first of eight registers a read fills.
constexpr std::uint32_t kDataOut = 0x30;
/// `CTLHI_REG`, at `0x50`: the data registers' width and the acknowledge
/// check.
constexpr std::uint32_t kControlHigh = 0x50;

/// `CNT_REG` bits `5` to `0`: the bytes, up to `kChunkBytes`.
constexpr BitField kCountBytes{5, 0};
/// `CTL_REG` bits `1` and `0`: `0`, a write.
constexpr std::uint32_t kDirectionWrite = 0;
/// `CTL_REG` bits `1` and `0`: `1`, a read.
constexpr std::uint32_t kDirectionRead = 1;
/// `CTL_REG` bits `5` and `4`: the bus speed; `1`, 390 kHz.
constexpr BitField kSpeed{5, 4};
/// `kSpeed`'s 390 kHz: `1`, which `kDivideClock` quarters.
constexpr std::uint32_t kSpeed390k = 1;
/// `CTL_REG` bit `7`: divides the bus speed by four.
constexpr std::uint32_t kDivideClock = Bit(7);
/// `CTL_REG` at 97.5 kHz, the device tree's `clock-frequency`: 390 kHz
/// divided, `0x90`.
constexpr std::uint32_t kControl97k = Put(kSpeed, kSpeed390k) | kDivideClock;
/// `CTL_REG` bit `6`: the interrupt line; Linux sets it while a transfer
/// runs, polled or not.
constexpr std::uint32_t kInterruptEnable = Bit(6);
/// `IIC_ENABLE` bit `0`: starts the transfer.
constexpr std::uint32_t kEnableStart = Bit(0);
/// `IIC_ENABLE` bit `1`: the transfer is done.
constexpr std::uint32_t kEnableDone = Bit(1);
/// `IIC_ENABLE` bit `2`: the display didn't acknowledge.
constexpr std::uint32_t kEnableNoAck = Bit(2);
/// `CTLHI_REG` bit `6`: four bytes a data register; the acknowledge check,
/// bit `1`, stays on.
constexpr std::uint32_t kWordRegisters = Bit(6);

/// The longest a transfer, or the wait for the last one's end, may take:
/// `100` ms, Linux's `I2C_TIMEOUT`. A bus without a display ends sooner,
/// with `kEnableNoAck`.
constexpr milliseconds kTransferTimeout{100};

/**
 * @brief Runs one transfer of a block read.
 * @param controller The DDC controller.
 * @param chunk The transfer, from `PlanEdidBlockRead()`.
 * @param block The block a read fills in at `chunk.offset`; a write leaves
 *        it.
 * @return `false` if the controller stays busy, the transfer doesn't end in
 *         time, or the display doesn't acknowledge; `true` otherwise.
 */
bool RunChunk(Mmio controller, const ddc::Chunk &chunk, EdidBlockSpan block) {
  if (chunk.send_address) {
    Write(controller + kChipAddress, chunk.chip);
  }
  Write(controller + kControlHigh, kWordRegisters);
  const std::uint32_t control = kControl97k | (chunk.read ? kDirectionRead : kDirectionWrite);
  Write(controller + kCount, Put(kCountBytes, static_cast<std::uint32_t>(chunk.bytes)));
  if (!chunk.read) {
    Write(controller + kDataIn, chunk.write_byte);
  }

  bool done = WaitForClear(controller + kEnable, kEnableDone, kTransferTimeout);
  if (done) {
    Write(controller + kControl, control | kInterruptEnable);
    Write(controller + kEnable, chunk.conditions | kEnableStart);
    done = WaitForSet(controller + kEnable, kEnableDone, kTransferTimeout);
    Write(controller + kControl, control);
    done = done && (Read(controller + kEnable) & kEnableNoAck) == 0;
  }
  Write(controller + kCount, 0);
  Write(controller + kEnable, 0);
  if (!done || !chunk.read) {
    return done;
  }

  const std::span<std::uint8_t> bytes = std::span<std::uint8_t>{block}.subspan(chunk.offset, chunk.bytes);
  for (std::size_t first = 0; first < bytes.size(); first += ddc::kRegisterBytes) {
    const auto word = static_cast<std::uint32_t>(first);
    ddc::Unpack(Read(controller + kDataOut + word), bytes.subspan(first));
  }
  return true;
}

/**
 * @brief Reads one EDID block.
 * @param controller The DDC controller.
 * @param number The block's number, from `0`.
 * @param block Where it goes.
 * @return `true` once every transfer of it ran; `false` at the first that
 *         didn't, the block then partly filled in.
 */
bool ReadBlock(Mmio controller, std::size_t number, EdidBlockSpan block) {
  const ddc::Plan plan = ddc::PlanEdidBlockRead(number);
  for (std::size_t index = 0; index < plan.count; index++) {
    if (!RunChunk(controller, plan.chunks.at(index), block)) {
      return false;
    }
  }
  return true;
}

}  // namespace

DisplayEdid ReadDdcEdid(Mmio controller) {
  // The controller as Linux leaves it after probing: interrupt off, word
  // data registers, 97.5 kHz.
  Write(controller + kControl, 0);
  Write(controller + kControlHigh, kWordRegisters);
  Write(controller + kControl, kControl97k);
  return ReadEdid([&](std::size_t number, EdidBlockSpan block) { return ReadBlock(controller, number, block); });
}

}  // namespace kms
