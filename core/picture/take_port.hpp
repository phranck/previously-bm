/**
 * @file take_port.hpp
 * @brief The one order in which a screen takes an HDMI port: `TakePort()`.
 *
 * A port the kernel takes runs the mode the firmware chose, which may be
 * one the picture can't be shown in, such as 640x480 on a display whose
 * EDID the firmware didn't read. So every screen takes its port the same
 * way: the port first, then the port's own mode, then the picture in it.
 * The Pi's kernel takes the console's port this way at the start and as
 * displays come and go (`Pi4Video` in
 * `boards/raspberry-pi/picture/video_output.cpp`), and the cube's own
 * display its port (`av::SecondScreen::Show()`).
 *
 * Pure, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PICTURE_TAKE_PORT_HPP_
#define PRVSLY_CORE_PICTURE_TAKE_PORT_HPP_

#include <utility>

namespace prvsly {

/**
 * @brief Takes a port, sets its mode, then places the picture in it.
 *
 * Nothing after the port is done where the port can't be taken, and the
 * picture is never placed before the mode.
 *
 * @tparam Attach A callable `bool()`.
 * @tparam SetMode A callable `void()`.
 * @tparam Place A callable `bool()`.
 * @param attach Takes the port: `true` once taken, `false` where it can't.
 * @param set_mode Sets the port's own mode, where the driver sets modes.
 * @param place Places the picture: `true` once it is shown or waits for its
 *        first frame, `false` where it can't be.
 * @return `true` where the port was taken and the picture placed; `false`
 *         where either failed.
 */
template <class Attach, class SetMode, class Place>
bool TakePort(Attach &&attach, SetMode &&set_mode, Place &&place) {
  if (!std::forward<Attach>(attach)()) {
    return false;
  }
  std::forward<SetMode>(set_mode)();
  return std::forward<Place>(place)();
}

}  // namespace prvsly

#endif  // PRVSLY_CORE_PICTURE_TAKE_PORT_HPP_
