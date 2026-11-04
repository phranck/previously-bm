/**
 * @file pixel_valve.hpp
 * @brief Whether a pixel valve is running.
 *
 * Both boards' HVS code and mode setters check it before they trust what
 * the pixel valve's registers say about the mode.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PIXEL_VALVE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PIXEL_VALVE_HPP_

#include "boards/raspberry-pi/display/mmio.hpp"
#include "boards/raspberry-pi/display/pv_fields.hpp"

namespace kms {

/**
 * @brief Whether a pixel valve runs.
 * @param pv The pixel valve's first register.
 * @return `true` if `CONTROL`'s `pv::Enable` and `V_CONTROL`'s
 *         `pv::VideoEnable` are both set; `false` otherwise, and the mode
 *         setter then knows no current mode (`HdmiModeSetter::Current()`).
 */
inline bool PixelValveRunning(Mmio pv) {
  return (Read(pv + pv::Control) & pv::Enable) != 0 && (Read(pv + pv::VControl) & pv::VideoEnable) != 0;
}

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PIXEL_VALVE_HPP_
