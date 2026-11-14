/**
 * @file scsi_led.cpp
 * @brief The SCSI activity LED's pin choice: see `scsi_led.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/gpio/scsi_led.hpp"

namespace prvsly {

namespace {

/// The last BCM GPIO on the 40-pin header: `27`.
constexpr unsigned kHeaderGpioLast = 27;
/// The serial port's transmit line: BCM GPIO `14`.
constexpr unsigned kSerialTxGpio = 14;
/// The serial port's receive line: BCM GPIO `15`.
constexpr unsigned kSerialRxGpio = 15;

}  // namespace

std::optional<unsigned> ScsiLedPin(int configured, FanPin fan) {
  if (configured < 0) {
    return std::nullopt;
  }
  const unsigned pin = static_cast<unsigned>(configured);
  if (pin > kHeaderGpioLast || pin == kSerialTxGpio || pin == kSerialRxGpio) {
    return std::nullopt;
  }
  if (fan.gpio != kNoFanPin && pin == fan.gpio) {
    return std::nullopt;
  }
  return pin;
}

}  // namespace prvsly
