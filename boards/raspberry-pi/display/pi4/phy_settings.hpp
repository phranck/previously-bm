/**
 * @file phy_settings.hpp
 * @brief The BCM2711 HDMI PHY's settings for a TMDS character rate, and the
 *        wiring of its output lanes.
 *
 * Source: the behaviour of the Linux vc4 display driver (register values
 * and lane wiring).
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 * The Pi 4's mode setting writes what it works out (`mode_setting.cpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI4_PHY_SETTINGS_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI4_PHY_SETTINGS_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace kms {

/// The PHY's lanes: `4`, three data lanes and the clock lane.
constexpr std::size_t kPhyLanes = 4;
/// The clock lane's number: `3`, which takes the band's clock drive; lanes
/// `0` to `2` take its data drive.
constexpr unsigned kClockLane = 3;

/** @brief What one lane is driven with, as a rate band gives it. */
struct LaneDrive {
  unsigned preemphasis = 0;      ///< Pre-emphasis, `0` to `7`; `0` by default.
  unsigned main_driver = 0;      ///< The main driver's strength, `0` to `31`; `0` by default.
  unsigned res_sel = 0;          ///< `RES_SEL`, `0` to `31`; `0` by default.
  unsigned termination = 0;      ///< The termination, `0` to `15`; `0` by default.
};

/** @brief The PHY's settings for a TMDS character rate. */
struct PhySettings {
  /// The VCO's rate, in Hz: the bit rate times the divider, `3` GHz or more;
  /// `0` by default.
  std::uint64_t vco_hz = 0;
  /// The VCO's rate over the bit rate, from `1`; `0` by default. Written to
  /// `CLK_DIV`.
  unsigned vco_divider = 0;
  /// `VCO_SEL`: `true` for the VCO above 4.5 GHz; `false` by default.
  bool vco_high = false;
  std::uint32_t rm_offset = 0;   ///< The rate manager's offset word for `vco_hz`; `0` by default.
  /// The charge pump current: `0x1C` below a 3.7 GHz VCO, `0x18` from it on;
  /// `0` by default.
  unsigned icp = 0;
  /// The VCO's gain, from the gain table: `0xF`, `0xC`, `0x6`, `0x5`, `0x7`,
  /// or `0x2` above 5.2 GHz; `0` by default.
  unsigned vco_gain = 0;
  std::array<LaneDrive, kPhyLanes> lanes{};  ///< Lanes 0, 1, 2 and the clock; all `0` by default.
};

/**
 * @brief The PHY's settings for a TMDS rate.
 *
 * The mode setter asks it whether a mode runs (`ModeSetter::PhyCanRun`) and
 * writes it as a mode is set.
 *
 * @param tmds_hz The TMDS character rate, in Hz.
 * @return The settings; `std::nullopt` for a rate of `0` or above 340 MHz
 *         (`kScramblingHz`), where HDMI needs scrambling, and the mode then
 *         can't run.
 */
std::optional<PhySettings> ComputePhy(std::uint64_t tmds_hz);

/**
 * @brief How a port's PHY is wired.
 * @param port `0` for HDMI0, `1` for HDMI1.
 * @return For each output (TX0, TX1, TX2, clock), the lane it carries:
 *         `0`, `1`, `2`, `3` on HDMI0, `1`, `0`, `3`, `2` on HDMI1. Each output
 *         takes that lane's drive.
 */
std::array<unsigned, kPhyLanes> PhyLanes(unsigned port);

/**
 * @brief `CHANNEL_SWAP` for a port's wiring.
 * @param port `0` for HDMI0, `1` for HDMI1.
 * @return Each output's lane in its own 4 bits, TX0's lowest: `0x3210` for
 *         HDMI0, `0x2301` for HDMI1.
 */
std::uint32_t PhyChannelSwap(unsigned port);

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI4_PHY_SETTINGS_HPP_
