/**
 * @file display.hpp
 * @brief The direct display driver of the board this kernel is built for.
 *
 * `kms::Display` is the Pi 5's (`pi5/display_driver.hpp`) with `RASPPI` `5`
 * or more, else the Pi 4's (`pi4/display_driver.hpp`), with the one
 * interface both share (`display_core.hpp`). `av::KmsScreen` drives it
 * (`boards/raspberry-pi/picture/kms_screen.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_BOARD_DISPLAY_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_BOARD_DISPLAY_HPP_

#if RASPPI >= 5
#include "boards/raspberry-pi/display/pi5/display_driver.hpp"
#else
#include "boards/raspberry-pi/display/pi4/display_driver.hpp"
#endif

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_BOARD_DISPLAY_HPP_
