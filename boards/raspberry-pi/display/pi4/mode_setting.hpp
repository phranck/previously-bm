/**
 * @file mode_setting.hpp
 * @brief The Pi 4's mode setting (`mode_setter.hpp`).
 *
 * HDMI0 or HDMI1 through pixel valve 2 or 4, at two pixels a clock, and
 * the BCM2711's HDMI PHY, which runs TMDS rates up to 340 MHz
 * (`ComputePhy()`). Video stops with black first and HDMI's video enable
 * cleared 1 ms later.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI4_MODE_SETTING_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI4_MODE_SETTING_HPP_

#include "boards/raspberry-pi/display/pi4/regs.hpp"
#include "boards/raspberry-pi/display/mode_setter.hpp"

#include <cstdint>
#include <span>

namespace kms {

/** @brief Switches the Pi 4's HDMI port between the modes in `video_modes.hpp`. */
class ModeSetter final : public HdmiModeSetter {
public:
  ModeSetter() = default;
  ModeSetter(const ModeSetter &) = delete;
  ModeSetter &operator=(const ModeSetter &) = delete;
  ModeSetter(ModeSetter &&) = delete;
  ModeSetter &operator=(ModeSetter &&) = delete;
  ~ModeSetter() = default;

private:
  [[nodiscard]] const PortWiring &BoardPort(unsigned port) const override { return Ports.at(port).wiring; }
  [[nodiscard]] std::span<const unsigned> PixelsPerClockTried() const override;
  [[nodiscard]] unsigned PixelsPerClock() const override { return pv::PixelsPerClock; }
  [[nodiscard]] unsigned FifoLevel() const override { return Ports.at(PortNumber()).fifo_level; }
  [[nodiscard]] bool PhyCanRun(std::uint64_t tmds_hz) const override;
  void SetPhy(std::uint64_t tmds_hz) override;
  void PowerDownPhy() override;
  [[nodiscard]] VideoStop StopVideoBits() const override;
};

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI4_MODE_SETTING_HPP_
