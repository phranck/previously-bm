/**
 * @file plugged_ports.hpp
 * @brief Which of the board's HDMI ports a display is plugged into.
 *
 * The kernel watches them for a display that comes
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

namespace kms {

/**
 * @brief The ports of this board a display is plugged into: `PluggedPorts()`
 *        in `hdmi.hpp` for the board's port table (`Ports`).
 * @return For each port, from HDMI0 on, `true` while a display is plugged
 *         into it.
 */
inline std::array<bool, Ports.size()> PluggedPorts() { return PluggedPorts(Ports); }

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_BOARD_PLUGGED_PORTS_HPP_
