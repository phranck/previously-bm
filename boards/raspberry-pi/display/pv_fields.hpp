/**
 * @file pv_fields.hpp
 * @brief The pixel valve registers and fields both boards' HDMI pixel
 *        valves share.
 *
 * What differs between the BCM2711's and the BCM2712's pixel valves is in
 * each board's `regs.hpp`. The mode setter writes them all as it sets a mode
 * (`HdmiModeSetter::SetPixelValve` and `HdmiModeSetter::Disable` in
 * `mode_setter.cpp`), and reads the timings back to name the firmware's
 * mode (`HdmiModeSetter::Current`).
 *
 * Source: the behaviour of the Linux vc4 display driver.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PV_FIELDS_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PV_FIELDS_HPP_

#include "core/bits/bits.hpp"

#include <cstdint>

/** @brief A pixel valve's registers, fields and values. */
namespace kms::pv {

/// `CONTROL`, at `0x00` from the pixel valve's first register: its FIFO, pixel
/// format, clock and whether it runs.
constexpr std::uint32_t Control = 0x00;
/// `V_CONTROL`, at `0x04`: continuous frames and video on.
constexpr std::uint32_t VControl = 0x04;
/// `VSYNCD_EVEN`, at `0x08`: the even field's vertical sync delay, written
/// `0` with each mode.
constexpr std::uint32_t VsyncdEven = 0x08;
/// `HORZA`, at `0x0C`: horizontal back porch and sync, in pixel valve clocks.
constexpr std::uint32_t HorzA = 0x0C;
/// `HORZB`, at `0x10`: horizontal front porch and active, in pixel valve
/// clocks.
constexpr std::uint32_t HorzB = 0x10;
/// `VERTA`, at `0x14`: vertical back porch and sync, in lines.
constexpr std::uint32_t VertA = 0x14;
/// `VERTB`, at `0x18`: vertical front porch and active, in lines.
constexpr std::uint32_t VertB = 0x18;
/// `MUX_CFG`, at `0x34`: the colour channels' order.
constexpr std::uint32_t MuxCfg = 0x34;

/// Bits `31` to `16`: `HORZA`, `VERTA`: back porch; `HORZB`, `VERTB`: front
/// porch. Horizontal ones are pixels over the pixels a clock.
constexpr BitField Porch{31, 16};
/// Bits `15` to `0`: `HORZA`, `VERTA`: sync; `HORZB`, `VERTB`: active.
constexpr BitField SyncOrActive{15, 0};

/// `CONTROL` bits `26` and `25`: the FIFO level's bits above its low 6, the
/// level shifted down by `FifoLevelLowBits`.
constexpr BitField FifoLevelHigh{26, 25};
/// `CONTROL` bits `20` to `15`: the FIFO level's low 6 bits.
constexpr BitField FifoLevelLow{20, 15};
/// The bits of the FIFO level in `FifoLevelLow`: `6`, so a level up to `255`
/// fits the two fields.
constexpr unsigned FifoLevelLowBits = 6;
/// `CONTROL` bits `23` to `21`: the pixel format.
constexpr BitField Format{23, 21};
/// `Format`'s 24-bit RGB: `0`, the one format the mode setter writes.
constexpr std::uint32_t Format24Bit = 0;
/// `CONTROL` bit `14`: clear the FIFO at the frame's start; set with each
/// mode.
constexpr std::uint32_t ClearAtStart = Bit(14);
/// `CONTROL` bit `13`: report a FIFO underflow; set with each mode.
constexpr std::uint32_t TriggerUnderflow = Bit(13);
/// `CONTROL` bit `12`: start at a line's start; set with each mode.
constexpr std::uint32_t WaitHstart = Bit(12);
/// `CONTROL` bits `3` and `2`: the pixel clock's source.
constexpr BitField ClockSelect{3, 2};
/// `ClockSelect`'s HDMI pixel clock: `0`, the one the mode setter writes.
constexpr std::uint32_t ClockHdmi = 0;
/// `CONTROL` bit `1`: clear the FIFO now; set as video stops and with each
/// new mode.
constexpr std::uint32_t FifoClear = Bit(1);
/// `CONTROL` bit `0`: the pixel valve runs. Cleared as a mode change starts,
/// set as it ends; `PixelValveRunning()` reads it.
constexpr std::uint32_t Enable = Bit(0);

/// `V_CONTROL` bit `1`: frame after frame; written with each mode.
constexpr std::uint32_t Continuous = Bit(1);
/// `V_CONTROL` bit `0`: video on. Cleared first as a mode change starts and
/// set once the HDMI side is ready; `PixelValveRunning()` reads it.
constexpr std::uint32_t VideoEnable = Bit(0);

/// `MUX_CFG` bits `5` to `2`: the colour channels' order.
constexpr BitField Mux{5, 2};
/// `Mux`'s channels as they come: `8`, the one the mode setter writes.
constexpr std::uint32_t MuxNoSwap = 8;

/// The pixels the HVS is late by, which the FIFO has to hold back: `6`.
/// `FifoLevelFor()` leaves room for them.
constexpr unsigned HvsLatencyPixels = 6;
/// The bytes a pixel takes in the FIFO: `3`, 24-bit RGB.
constexpr unsigned FifoBytesPerPixel = 3;

/**
 * @brief A FIFO's level: its size less what the HVS's latency takes.
 *
 * Each board's `regs.hpp` works its pixel valve's level out with it, and
 * `HdmiModeSetter::SetPixelValve` writes the level into `CONTROL`.
 *
 * @param fifo_bytes The FIFO's size in bytes, at least `18`.
 * @return The level for `CONTROL`'s FIFO level fields: @p fifo_bytes less
 *         `18`.
 */
constexpr unsigned FifoLevelFor(unsigned fifo_bytes) {
  return fifo_bytes - FifoBytesPerPixel * HvsLatencyPixels;
}

}  // namespace kms::pv

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PV_FIELDS_HPP_
