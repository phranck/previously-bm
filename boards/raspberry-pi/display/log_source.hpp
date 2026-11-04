/**
 * @file log_source.hpp
 * @brief How the direct display drivers write to the log.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_LOG_SOURCE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_LOG_SOURCE_HPP_

#include "core/hdmi/timing.hpp"
#include "core/text/text_line.hpp"

#include <cstdint>

namespace kms {

/// The name the drivers' lines carry in the log: `"kms"`, which Circle's
/// logger writes before the line and `": "`. The HVS taken over, the EDID,
/// the video modes, the picture and the HDMI sound's clock log under it.
constexpr const char *kLogSource = "kms";

/// Decimals of a frame rate or a mode's refresh in a log line: `2`, enough
/// to tell 59.94 Hz from 60.
constexpr unsigned kFpsLogDecimals = 2;

/// Hertz in a kilohertz: `1000`, as the log gives a pixel clock in kHz.
constexpr std::uint32_t kHzPerKhz = 1000;

/**
 * @brief A mode as a log line names it.
 * @param timing The mode.
 * @return Its size, refresh and pixel clock, and its VIC if it has one:
 *         `"1920x1080 at 60.00 Hz (148500 kHz, VIC 16)"`; without a VIC,
 *         as for a display's own timing, the part from `", VIC"` on is left
 *         out.
 */
inline prvsly::TextLine ModeText(const Timing &timing) {
  prvsly::TextLine text;
  text << timing.h_active << 'x' << timing.v_active << " at "
       << prvsly::Fixed{.value = timing.Refresh(), .decimals = kFpsLogDecimals} << " Hz ("
       << timing.pixel_hz / kHzPerKhz << " kHz";
  if (timing.vic != 0) {
    text << ", VIC " << timing.vic;
  }
  text << ')';
  return text;
}

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_LOG_SOURCE_HPP_
