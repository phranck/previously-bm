/**
 * @file phy_settings.cpp
 * @brief The BCM2711 HDMI PHY's settings: see `phy_settings.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/display/pi4/phy_settings.hpp"

#include "core/hdmi/tmds.hpp"

namespace kms {

namespace {

// The VCO: the bit rate times the smallest divider that reaches 3 GHz;
// "high" above 4.5 GHz.
/// The slowest the VCO runs: `3000000000` Hz, 3 GHz; the divider grows until
/// the VCO reaches it.
constexpr std::uint64_t kVcoMinHz = 3000000000ULL;
/// Above this the VCO is "high": `4500000000` Hz, 4.5 GHz, which sets
/// `VCO_SEL`.
constexpr std::uint64_t kVcoHighHz = 4500000000ULL;

// The charge pump current, by VCO rate.
/// Below this VCO rate the low current: `3700000000` Hz, 3.7 GHz.
constexpr std::uint64_t kIcpLowBelowHz = 3700000000ULL;
constexpr unsigned kIcpLow = 0x1C;                       ///< The current below it: `0x1C`.
constexpr unsigned kIcpHigh = 0x18;                      ///< The current from it on: `0x18`.

// The VCO's gain: the first row whose rate the VCO is below.
/** @brief One row of the VCO's gain table. */
struct GainRow {
  std::uint64_t below_hz;      ///< VCO rates below this, in Hz...
  unsigned gain;               ///< ...take this gain.
};
/// The VCO's gain table: below 3.35 GHz `0xF`, 3.7 GHz `0xC`, 4.05 GHz `0x6`,
/// 4.8 GHz `0x5`, 5.2 GHz `0x7`.
constexpr std::array<GainRow, 5> kGainRows = {{
    {.below_hz = 3350000000ULL, .gain = 0xF},
    {.below_hz = 3700000000ULL, .gain = 0xC},
    {.below_hz = 4050000000ULL, .gain = 0x6},
    {.below_hz = 4800000000ULL, .gain = 0x5},
    {.below_hz = 5200000000ULL, .gain = 0x7},
}};
constexpr unsigned kGainAbove = 0x2;  ///< The gain from the table's last row on, 5.2 GHz: `0x2`.

// Lane drive by rate band (up to and including MAX_HZ): the data lanes',
// then the clock lane's.
/** @brief One rate band's lane drive. */
struct Band {
  std::uint64_t max_hz = 0;    ///< TMDS rates up to and including this, in Hz; `0` by default.
  LaneDrive data;              ///< The data lanes' drive.
  LaneDrive clock;             ///< The clock lane's drive.
};
/// The rate bands, up to 50, 75, 165, 250 and 340 MHz, each with its data
/// and clock drive as Linux sets them. 1080p at 60 Hz, 148.5 MHz, takes the
/// third.
constexpr std::array<Band, 5> kBands = {{
    {.max_hz = 50000000,
     .data = {.preemphasis = 0, .main_driver = 0x0A, .res_sel = 0x12, .termination = 0},
     .clock = {.preemphasis = 0, .main_driver = 0x0A, .res_sel = 0x18, .termination = 0}},
    {.max_hz = 75000000,
     .data = {.preemphasis = 0, .main_driver = 0x09, .res_sel = 0x12, .termination = 0},
     .clock = {.preemphasis = 0, .main_driver = 0x0C, .res_sel = 0x18, .termination = 3}},
    {.max_hz = 165000000,
     .data = {.preemphasis = 0, .main_driver = 0x09, .res_sel = 0x12, .termination = 0},
     .clock = {.preemphasis = 0, .main_driver = 0x0C, .res_sel = 0x18, .termination = 3}},
    {.max_hz = 250000000,
     .data = {.preemphasis = 0, .main_driver = 0x0F, .res_sel = 0x12, .termination = 1},
     .clock = {.preemphasis = 0, .main_driver = 0x0C, .res_sel = 0x18, .termination = 3}},
    {.max_hz = 340000000,
     .data = {.preemphasis = 2, .main_driver = 0x0D, .res_sel = 0x12, .termination = 1},
     .clock = {.preemphasis = 0, .main_driver = 0x0C, .res_sel = 0x18, .termination = 0xF}},
}};

/// HDMI0's outputs carry the lanes in order; HDMI1's TX0 lane 1, TX1 lane
/// 0, TX2 the clock and its clock output lane 2.
constexpr std::array<std::array<unsigned, kPhyLanes>, 2> kWiring = {{
    {0, 1, 2, kClockLane},
    {1, 0, kClockLane, 2},
}};
constexpr unsigned kChannelSwapBits = 4;  ///< One output's lane in `CHANNEL_SWAP`: `4` bits.

}  // namespace

std::optional<PhySettings> ComputePhy(std::uint64_t tmds_hz) {
  if (tmds_hz == 0 || tmds_hz > kScramblingHz) {
    return std::nullopt;
  }
  PhySettings phy;
  const std::uint64_t bit_hz = kTmdsBitsPerCharacter * tmds_hz;
  phy.vco_divider = 1;
  while (bit_hz * phy.vco_divider < kVcoMinHz) {
    phy.vco_divider++;
  }
  phy.vco_hz = bit_hz * phy.vco_divider;
  phy.vco_high = phy.vco_hz > kVcoHighHz;
  phy.rm_offset = RateManagerOffset(phy.vco_hz);
  phy.icp = phy.vco_hz < kIcpLowBelowHz ? kIcpLow : kIcpHigh;
  phy.vco_gain = kGainAbove;
  for (const GainRow &row : kGainRows) {
    if (phy.vco_hz < row.below_hz) {
      phy.vco_gain = row.gain;
      break;
    }
  }
  const Band *band = &kBands.back();
  for (const Band &candidate : kBands) {
    if (tmds_hz <= candidate.max_hz) {
      band = &candidate;
      break;
    }
  }
  for (unsigned lane = 0; lane < kPhyLanes; lane++) {
    phy.lanes.at(lane) = lane == kClockLane ? band->clock : band->data;
  }
  return phy;
}

std::array<unsigned, kPhyLanes> PhyLanes(unsigned port) { return kWiring.at(port); }

std::uint32_t PhyChannelSwap(unsigned port) {
  std::uint32_t swap = 0;
  const std::array<unsigned, kPhyLanes> lanes = PhyLanes(port);
  for (unsigned output = 0; output < kPhyLanes; output++) {
    swap |= std::uint32_t{lanes.at(output)} << (kChannelSwapBits * output);
  }
  return swap;
}

}  // namespace kms
