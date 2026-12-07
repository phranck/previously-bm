/**
 * @file channel_check.hpp
 * @brief Whether the Pi 4's HVS channel feeding a port can be taken over,
 *        from its registers.
 *
 * `Hvs::FindChannel()` (`hvs_output.cpp`) reads the registers and asks this.
 * Knows nothing of the hardware, so the host tests
 * (`pi4_display_test.cpp`) cover it with the values a Pi 4 reads.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI4_CHANNEL_CHECK_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI4_CHANNEL_CHECK_HPP_

#include "boards/raspberry-pi/display/pi4/regs.hpp"
#include "boards/raspberry-pi/display/refusal.hpp"
#include "core/bits/bits.hpp"

#include <cstdint>

namespace kms {

/**
 * @brief Whether a channel the output mux names for a port runs, with a
 *        size, from one read of each of its registers.
 *
 * Only a channel that is not enabled or whose state reads
 * `hvs::ModeDisabled` is refused as stopped. A running channel's state reads
 * other values than its usual `2` for moments twice a frame, so a check for
 * `2` alone refuses a running channel now and then.
 *
 * @param ctrl The channel's `DISPCTRLx`.
 * @param stat The channel's `DISPSTATx`.
 * @return `Refusal::kChannelStopped` if `hvs::CtrlEnable` is clear or the
 *         state is `hvs::ModeDisabled`; `Refusal::kNoSize` if the width or
 *         the height is `0`; `Refusal::kNone` if it can be taken over.
 */
constexpr Refusal ChannelRefusal(std::uint32_t ctrl, std::uint32_t stat) {
  if ((ctrl & hvs::CtrlEnable) == 0 || Get(hvs::StatMode, stat) == hvs::ModeDisabled) {
    return Refusal::kChannelStopped;
  }
  if (Get(hvs::CtrlWidth, ctrl) == 0 || Get(hvs::CtrlHeight, ctrl) == 0) {
    return Refusal::kNoSize;
  }
  return Refusal::kNone;
}

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI4_CHANNEL_CHECK_HPP_
