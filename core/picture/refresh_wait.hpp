/**
 * @file refresh_wait.hpp
 * @brief When a frame handed to an HVS has had its refresh.
 *
 * The Control Board, its messages and the refresh measurement show a frame and
 * wait for the display's next refresh before they go on. On the HVS the
 * picture's worker shows the frame and returns, and core 1 waits for the
 * refresh by this condition (`kms::Frames::WaitForRefresh()` in
 * `boards/raspberry-pi/display/frames.hpp`), as its idle time.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PICTURE_REFRESH_WAIT_HPP_
#define PRVSLY_CORE_PICTURE_REFRESH_WAIT_HPP_

namespace prvsly {

/**
 * @brief Whether a frame handed to an HVS has had its refresh.
 *
 * Both have to hold: the HVS has started a frame since the frame was handed
 * over, and the buffer drawn next is off the screen. A frame the screen
 * already showed is not flipped, and it still waits for one refresh, so a
 * caller that waits at every frame keeps the display's pace. A flip made
 * after the count moved on keeps the buffer drawn next on the screen until
 * the count moves again.
 *
 * @param from The HVS's frame count as the frame was handed over, from `0`
 *        to `hvs::FrameCountMask`.
 * @param buffer_free Whether the buffer drawn next is off the screen
 *        (`kms::Frames::BackBufferFree()`): `false` from a flip until the
 *        count moves past the flip's.
 * @param now The HVS's frame count now, in the same range.
 * @return `true` once both hold; `false` while either does not.
 */
[[nodiscard]] constexpr bool RefreshShown(unsigned from, bool buffer_free, unsigned now) {
  return buffer_free && now != from;
}

}  // namespace prvsly

#endif  // PRVSLY_CORE_PICTURE_REFRESH_WAIT_HPP_
