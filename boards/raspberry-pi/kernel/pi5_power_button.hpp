/**
 * @file pi5_power_button.hpp
 * @brief Reading the Pi 5's power button, and the Pi 500's power key.
 *
 * Both are GPIO 20 of the BCM2712's own GPIO block (`"gio"`, Circle's
 * `ARM_GPIO1_BASE`), low while pressed. `HeldSignal`
 * (`core/watch/held_signal.hpp`) debounces it for `kPi5PowerButtonDebounce`,
 * and the kernel reads it on core 0 between interrupts (`Kernel::Run`).
 *
 * Sources: Raspberry Pi Linux device trees, `bcm2712-rpi-5-b.dts`
 * (`pwr_button`: `gpio-keys`, `KEY_POWER`, `<&gio 20 GPIO_ACTIVE_LOW>`,
 * `debounce-interval` 50, pull-up) and `bcm2712-rpi-500.dts` (the same
 * key); `bcm2712.dtsi` (`gio` at `0x7D508500`); Circle,
 * `include/circle/bcm2712.h` (`ARM_GPIO1_DATA0`, the first bank's levels).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_KERNEL_PI5_POWER_BUTTON_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_KERNEL_PI5_POWER_BUTTON_HPP_

#include <circle/bcm2712.h>
#include <circle/memio.h>

#include <chrono>

/// How long the button has to be held before it counts as a press: `50` ms,
/// the device tree's `debounce-interval`. A shorter time lets the contacts'
/// bounce count as a press; a longer one ignores a quick press.
constexpr std::chrono::milliseconds kPi5PowerButtonDebounce{50};

/// The button's line in the first bank of the BCM2712's own GPIO block:
/// `20`, the bit of `ARM_GPIO1_DATA0` that `Pi5PowerButtonDown()` reads.
constexpr unsigned kPi5PowerButtonGpio = 20;

/**
 * @brief Whether the power button is pressed now.
 * @return `true` while it is held down, its line low; `false` while it is
 *         up. A press of 50 ms or more makes the kernel ask the emulator to
 *         switch off.
 */
inline bool Pi5PowerButtonDown() { return (read32(ARM_GPIO1_DATA0) & (1U << kPi5PowerButtonGpio)) == 0; }

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_KERNEL_PI5_POWER_BUTTON_HPP_
