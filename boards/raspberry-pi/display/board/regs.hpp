/**
 * @file regs.hpp
 * @brief The display registers of the board this kernel is built for.
 *
 * The Pi 5's (`boards/raspberry-pi/display/pi5/regs.hpp`) with `RASPPI` `5`
 * or more, else the Pi 4's (`boards/raspberry-pi/display/pi4/regs.hpp`),
 * for code outside the drivers that drives the same HDMI ports
 * (`boards/raspberry-pi/sound/hdmi_sound_device.cpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_BOARD_REGS_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_BOARD_REGS_HPP_

#if RASPPI >= 5
#include "boards/raspberry-pi/display/pi5/regs.hpp"
#else
#include "boards/raspberry-pi/display/pi4/regs.hpp"
#endif

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_BOARD_REGS_HPP_
