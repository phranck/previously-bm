/**
 * @file plugged_ports.hpp
 * @brief Which of the board's HDMI ports a display is plugged into.
 *
 * Both boards' `Hvs::Attach()` try those ports first (`kms::TakePort()` in
 * `port_choice.hpp`), the kernel watches them for a display that comes
 * (`HostAv::WatchDisplays()`), and the admin reports them
 * (`HdmiDisplays()` in `boards/raspberry-pi/admin/pi_platform.cpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_BOARD_PLUGGED_PORTS_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_BOARD_PLUGGED_PORTS_HPP_

#include "boards/raspberry-pi/display/board/regs.hpp"
#include "boards/raspberry-pi/display/hdmi.hpp"

#include <array>
#include <cstddef>

namespace kms {

/**
 * @brief The ports a display is plugged into, as each port's `HOTPLUG` says
 *        (`DisplayPlugged()`).
 *
 * A read of a status register, which changes nothing on the port.
 * `hdmi_force_hotplug` in `config.txt` doesn't set the bit: it says only
 * whether a display is really there.
 *
 * @return For each port of the board's port table (`Ports`), from HDMI0 on,
 *         `true` while a display is plugged into it.
 */
inline std::array<bool, Ports.size()> PluggedPorts() {
  std::array<bool, Ports.size()> plugged{};
  for (std::size_t port = 0; port < Ports.size(); ++port) {
    plugged.at(port) = DisplayPlugged(Ports.at(port).wiring.hdmi);
  }
  return plugged;
}

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_BOARD_PLUGGED_PORTS_HPP_
