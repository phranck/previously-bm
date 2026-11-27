/**
 * @file activity.cpp
 * @brief The GPIO activity output: see `activity.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/gpio/activity.hpp"

namespace prvsly {

bool GpioActivity::Start(unsigned pin) {
  if (m_bStarted || pin >= GPIO_PINS) {
    return false;
  }
  m_Pin.AssignPin(pin);
  m_Pin.SetMode(GPIOModeOutput);
  m_Pin.Write(LOW);
  m_bStarted = true;
  return true;
}

}  // namespace prvsly
