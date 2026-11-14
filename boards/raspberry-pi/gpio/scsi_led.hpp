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

/// What Circle's `CKernelOptions::GetGPIOFanPin()` returns where `gpiofanpin`
/// in `cmdline.txt` names no fan pin: `0`, so no header pin is the fan's.
constexpr unsigned kNoFanPin = 0;

/**
 * @brief The pin that `gpiofanpin` in `cmdline.txt` gives Circle's CPU throttle.
 *
 * The throttle assigns its own `CGPIOPin` to it, on the Pi 4 and the Pi 5
 * alike. It is a type of its own, so a call to `ScsiLedPin()` cannot swap it
 * with the configured LED pin. The kernel's own default fan pin, GPIO45 on the
 * Pi 5, is not on the header, so only `gpiofanpin` can name a header pin.
 */
struct FanPin {
  /// The BCM GPIO, as `CKernelOptions::GetGPIOFanPin()` returns it; `kNoFanPin`, the default, where `gpiofanpin` names none.
  unsigned gpio = kNoFanPin;
};

/**
 * @brief Validates the `scsi_led_gpio` setting.
 * @param configured The configured BCM GPIO number; any negative value disables the LED.
 * @param fan The fan's pin, which the LED cannot share.
 * @return The pin when it is on the 40-pin header and reserved neither for the
 *         serial port nor for the fan; `std::nullopt` otherwise. The Pi 5's
 *         power button uses the BCM2712's separate GPIO block, not header GPIO20.
 */
std::optional<unsigned> ScsiLedPin(int configured, FanPin fan);

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_GPIO_SCSI_LED_HPP_
