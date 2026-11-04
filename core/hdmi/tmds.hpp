/**
 * @file tmds.hpp
 * @brief What both boards' HDMI PHYs share.
 *
 * TMDS's ten bits a character, the character rate above which HDMI needs
 * scrambling (which the kernel doesn't do), and the rate manager's offset
 * word, which tells the PLL its VCO's rate in units of the 54 MHz crystal.
 *
 * Source: the behaviour of the Linux vc4 display driver.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_HDMI_TMDS_HPP_
#define PRVSLY_CORE_HDMI_TMDS_HPP_

#include "core/bits/bits.hpp"

#include <cstdint>

namespace kms {

/// The bits TMDS sends for each 8-bit character: `10`. The bit rate is this
/// many times the character rate. Both boards' PHY settings work out the
/// bit rate by it, and from the bit rate the VCO's divider and rate
/// (`ComputePhy` in `boards/raspberry-pi/display/pi4/phy_settings.cpp`,
/// `ComputePi5Phy` in `pi5/phy_settings.cpp`).
constexpr std::uint64_t kTmdsBitsPerCharacter = 10;
/// The fastest character rate HDMI runs without scrambling: 340 MHz. Above
/// it HDMI needs scrambling, which the kernel doesn't do, so both boards'
/// PHY settings refuse a faster rate (`ComputePhy` in
/// `boards/raspberry-pi/display/pi4/phy_settings.cpp`, `ComputePi5Phy` in
/// `pi5/phy_settings.cpp`), and no such mode runs: the mode setter's
/// `CanRun()` is `false` for it (`HdmiModeSetter::CanRun` in
/// `boards/raspberry-pi/display/mode_setter.cpp`), and the kernel logs that
/// the port can't run the mode and keeps the size that runs
/// (`DisplayCore::MatchRate` in `display_core.hpp`).
constexpr std::uint64_t kScramblingHz = 340000000;
/// The crystal the PHY's PLL is measured against: 54 MHz.
/// `RateManagerOffset()` divides the VCO's rate by it.
constexpr std::uint64_t kCrystalHz = 54000000;

/**
 * @brief The rate manager's offset word for a VCO rate.
 *
 * Both boards' PHY settings work it out (`ComputePhy`, `ComputePi5Phy`), and
 * `ModeSetter::SetPhy` writes it into the rate manager's `OFFSET` register
 * (`RmOffset` in `boards/raspberry-pi/display/pi4/regs.hpp` and
 * `pi5/regs.hpp`).
 *
 * @param vco_hz The VCO's rate in hertz: 3 GHz or more on the Pi 4, and
 *        from 8 GHz to below 12 GHz on the Pi 5.
 * @return The VCO's rate in units of the crystal, with `21` fraction bits,
 *         in bits `30` to `0`, and bit `31`, offset only, set. A rate of
 *         1024 times the crystal or more loses its high bits, which neither
 *         board's VCO reaches.
 */
constexpr std::uint32_t RateManagerOffset(std::uint64_t vco_hz) {
  // The fraction bits of the rate: `21`.
  constexpr unsigned kFractionBits = 21;
  // Where the rate goes: bits `30` to `0`.
  constexpr BitField kOffset{30, 0};
  // Offset only: bit `31`, always set.
  constexpr std::uint32_t kOffsetOnly = Bit(31);
  return Put(kOffset, static_cast<std::uint32_t>((vco_hz << kFractionBits) / kCrystalHz)) | kOffsetOnly;
}

}  // namespace kms

#endif  // PRVSLY_CORE_HDMI_TMDS_HPP_
