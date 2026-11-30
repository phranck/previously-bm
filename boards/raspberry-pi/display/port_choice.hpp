/**
 * @file port_choice.hpp
 * @brief Which HDMI port's HVS channel the kernel takes over, in which order
 *        it tries them.
 *
 * Both boards' `Hvs::Attach()` (`pi4/hvs_output.cpp`, `pi5/hvs_output.cpp`)
 * try the ports this way. Knows nothing of the hardware, so the host tests
 * (`display_test.cpp`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PORT_CHOICE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PORT_CHOICE_HPP_

#include <array>
#include <cstddef>
#include <optional>

namespace kms {

/**
 * @brief Takes the channel of one port, trying them in order.
 *
 * With @p only, that port alone. Without it, each port a display is
 * plugged into, then each port, from HDMI0 on, so a channel the firmware
 * runs without a display, as with `hdmi_force_hotplug`, comes after the one
 * the display shows.
 *
 * @tparam Ports How many ports the board has.
 * @tparam Take Called as `bool(unsigned port)`; takes that port's channel
 *         over where it is fed and answers whether it did.
 * @param only The port asked for, from `0`; `std::nullopt` for the order
 *        above.
 * @param plugged For each port, `true` while a display is plugged into it.
 * @param take Takes a port's channel.
 * @return `true` once @p take took one; `false` if none was taken, also for
 *         an @p only past the last port, which is never tried.
 */
template <std::size_t Ports, typename Take>
bool TakePort(std::optional<unsigned> only, const std::array<bool, Ports> &plugged, Take take) {
  if (only) {
    return *only < Ports && take(*only);
  }
  for (unsigned port = 0; port < Ports; ++port) {
    if (plugged.at(port) && take(port)) {
      return true;
    }
  }
  for (unsigned port = 0; port < Ports; ++port) {
    if (take(port)) {
      return true;
    }
  }
  return false;
}

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PORT_CHOICE_HPP_
