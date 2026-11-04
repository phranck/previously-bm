/**
 * @file phy_settings.hpp
 * @brief The BCM2712 HDMI PHY's settings for a TMDS character rate.
 *
 * Its PLL's VCO divider, the rate manager's offset, the lane driver words,
 * and the PLL's fixed set-up words.
 *
 * Source: the behaviour of the Linux vc4 display driver.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 * The Pi 5's mode setting writes what it works out (`mode_setting.cpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_PHY_SETTINGS_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_PHY_SETTINGS_HPP_

#include <array>
#include <cstdint>
#include <optional>

namespace kms {

/** @brief The BCM2712 PHY's settings for a TMDS character rate. */
struct Pi5Phy {
  /// The VCO's rate over the bit rate: the middle of those keeping the VCO
  /// at 8 GHz or more and below 12 GHz; `0` by default.
  unsigned vco_divider = 0;
  std::uint64_t vco_hz = 0;      ///< The VCO's rate, in Hz; `0` by default.
  std::uint32_t rm_offset = 0;   ///< The rate manager's offset word, "offset only" set; `0` by default.
  /// TX0's, TX1's and TX2's driver word, by rate band: `0x80828700` up to
  /// 222 MHz, `0xC0870000` up to 297 MHz, `0x848F8700` above; `0` by default.
  std::uint32_t data_lane = 0;
  /// The clock lane's driver word: `0x80828700`, `0xC0870800` or `0x849F8F00`
  /// by the same bands; `0` by default.
  std::uint32_t clock_lane = 0;
  std::uint32_t word_select = 0; ///< `TMDS_CLK_WORD_SEL`: `0` for every rate, and by default.
};

/**
 * @brief The PHY's settings for a TMDS rate.
 *
 * The mode setter asks it whether a mode runs (`ModeSetter::PhyCanRun`) and
 * writes it as a mode is set.
 *
 * @param tmds_hz The TMDS character rate, in Hz.
 * @return The settings; `std::nullopt` for a rate of `0`, or above
 *         `kScramblingHz`, 340 MHz, where HDMI needs scrambling, and the mode
 *         then can't run.
 */
std::optional<Pi5Phy> ComputePi5Phy(std::uint64_t tmds_hz);

/// The PLL's nine fixed set-up words, `PLL_MISC_0` to `PLL_MISC_8`, as Linux
/// writes them; `ModeSetter::SetPhy` writes them right after powering the
/// PHY down, the same for every rate.
constexpr std::array<std::uint32_t, 9> PllMisc = {
    0x810C6000, 0x00B8C451, 0x46402E31, 0x00B8C005, 0x42410261,
    0xCC021001, 0xC8301C80, 0xB0804444, 0xF80F8000,
};

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_PHY_SETTINGS_HPP_
