/**
 * @file scsi_led.hpp
 * @brief Choosing the GPIO for the NeXT's SCSI activity LED.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_GPIO_SCSI_LED_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_GPIO_SCSI_LED_HPP_

#include <optional>

namespace prvsly {

/**
 * @brief Validates the `scsi_led_gpio` setting.
 * @param configured The configured BCM GPIO number; any negative value disables the LED.
 * @return The pin when it is on the 40-pin header and not reserved for the
 *         serial port; `std::nullopt` otherwise. The Pi 5's power button uses
 *         the BCM2712's separate GPIO block, not header GPIO20.
 */
std::optional<unsigned> ScsiLedPin(int configured);

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_GPIO_SCSI_LED_HPP_
