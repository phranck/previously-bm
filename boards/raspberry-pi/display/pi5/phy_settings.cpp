/**
 * @file phy_settings.cpp
 * @brief The BCM2712 HDMI PHY's settings: see `phy_settings.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/display/pi5/phy_settings.hpp"

#include "core/hdmi/tmds.hpp"
#include "core/numbers/rounding.hpp"

namespace kms {

namespace {

/// The slowest the PLL's VCO runs: `8000000000` Hz, 8 GHz; the smallest
/// divider reaching it is the lowest tried.
constexpr std::uint64_t kVcoMinHz = 8000000000ULL;
/// Its rate stays below this: `12000000000` Hz, 12 GHz; the largest divider
/// below it is the highest tried.
constexpr std::uint64_t kVcoMaxHz = 12000000000ULL;

/** @brief The lane driver words for a band of TMDS rates. */
struct LaneRow {
  std::uint64_t max_hz;        ///< Rates up to and including this, in Hz; no default.
  std::uint32_t data;          ///< The data lanes' word; no default.
  std::uint32_t clock;         ///< The clock lane's word; no default.
};
/// The bands, slowest first: up to 222 MHz, 297 MHz and 597.000044 MHz, as
/// Linux has them; a rate is at most 340 MHz, so the last covers 297 MHz to
/// 340 MHz.
constexpr std::array<LaneRow, 3> kLaneRows = {{
    {.max_hz = 222000000, .data = 0x80828700, .clock = 0x80828700},
    {.max_hz = 297000000, .data = 0xC0870000, .clock = 0xC0870800},
    {.max_hz = 597000044, .data = 0x848F8700, .clock = 0x849F8F00},
}};

}  // namespace

std::optional<Pi5Phy> ComputePi5Phy(std::uint64_t tmds_hz) {
  if (tmds_hz == 0 || tmds_hz > kScramblingHz) {
    return std::nullopt;
  }
  // The VCO is the bit rate times a divider: the middle one of those
  // keeping it between 8 and 12 GHz.
  const std::uint64_t bit_hz = kTmdsBitsPerCharacter * tmds_hz;
  const std::uint64_t low = prvsly::DivideRoundingUp(kVcoMinHz, bit_hz);
  std::uint64_t high = low;
  while (bit_hz * (high + 1) < kVcoMaxHz) {
    high++;
  }
  Pi5Phy phy;
  phy.vco_divider = static_cast<unsigned>(low + (high - low) / 2);
  phy.vco_hz = bit_hz * phy.vco_divider;
  phy.rm_offset = RateManagerOffset(phy.vco_hz);
  const LaneRow *row = &kLaneRows.back();
  for (const LaneRow &candidate : kLaneRows) {
    if (tmds_hz <= candidate.max_hz) {
      row = &candidate;
      break;
    }
  }
  phy.data_lane = row->data;
  phy.clock_lane = row->clock;
  phy.word_select = 0;
  return phy;
}

}  // namespace kms
