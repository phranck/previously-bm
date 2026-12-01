/**
 * @file mode_setting.hpp
 * @brief The Pi 5's mode setting (`mode_setter.hpp`).
 *
 * HDMI0 or HDMI1 through pixel valve 0 or 1, at the pixels a clock, odd
 * timing and pipe set-up the firmware chose, and the BCM2712's HDMI PHY,
 * which runs TMDS rates up to 340 MHz (`ComputePi5Phy()`). Video stops with
 * black and a blanked picture while HDMI's video enable stays set.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_MODE_SETTING_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_MODE_SETTING_HPP_

#include "boards/raspberry-pi/display/pi5/regs.hpp"
#include "boards/raspberry-pi/display/mode_setter.hpp"

#include <cstdint>
#include <span>

namespace kms {

/** @brief Switches the Pi 5's HDMI port between the modes in `video_modes.hpp`. */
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
  void NoteFirmwarePixelValve(unsigned pixels_per_clock) override;
  [[nodiscard]] unsigned PixelsPerClock() const override { return m_nPpc; }
  [[nodiscard]] unsigned FifoLevel() const override { return pv::FifoLevel; }
  [[nodiscard]] std::uint32_t VControlExtra() const override { return m_nOddTiming; }
  void WritePixelValveExtras() override;
  [[nodiscard]] bool PhyCanRun(std::uint64_t tmds_hz) const override;
  void SetPhy(std::uint64_t tmds_hz) override;
  void PowerDownPhy() override;
  [[nodiscard]] VideoStop StopVideoBits() const override;
  [[nodiscard]] std::optional<DisplayEdid> ReadEdidOverDdc() override;

  // The firmware's pixel valve set-up, kept when re-timing; read once.
  /// Its pixels a clock, `1` or `2`; `pv::PixelsPerClock`, `1`, until read.
  unsigned m_nPpc = pv::PixelsPerClock;
  /// `V_CONTROL`'s odd timing bit, set or clear as the firmware had it;
  /// `pv::OddTiming`, set, until read.
  std::uint32_t m_nOddTiming = pv::OddTiming;
  /// `PIPE_INIT_CTRL` as the firmware had it; `pv::PipeInit`, `0x111`, until
  /// read.
  std::uint32_t m_nPipeInit = pv::PipeInit;
};

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_MODE_SETTING_HPP_
