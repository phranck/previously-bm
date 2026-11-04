/**
 * @file power_button.hpp
 * @brief The Pi 5's power button, debounced, as Shut Down.
 *
 * The button counts once it has been held for 50 ms, the device trees'
 * debounce time, and only after it has been seen released: a button held
 * at start up, or held on after a press, doesn't count again.
 *
 * Source: Raspberry Pi Linux device trees, `bcm2712-rpi-5-b.dts`
 * (`pwr_button`: `gpio-keys`, `KEY_POWER`, `debounce-interval` `50`).
 *
 * Pure, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_WATCH_POWER_BUTTON_HPP_
#define PRVSLY_CORE_WATCH_POWER_BUTTON_HPP_

#include <chrono>

/**
 * @brief A button read now and then, as presses.
 *
 * The Pi 5's kernel reads its power button through one between interrupts
 * (`Kernel::Run` in `boards/raspberry-pi/kernel/pi_kernel.cpp`). Each press it
 * counts logs `"Power button: Shut Down"` and asks for the Pi to switch off
 * once the NeXT's files are written (`prvsly_next_request_power`).
 */
class PowerButton {
public:
  /// How long the button has to be held before it counts: 50 ms, the debounce
  /// time of the Pi 5's device tree. A shorter time lets the contacts' bounce
  /// count as a press; a longer one ignores a quick press.
  static constexpr std::chrono::milliseconds kDebounce{50};

  /**
   * @brief Takes the button's state at a time.
   * @param down `true` while the button is pressed, `false` while it is up.
   * @param now When, on a clock that only goes forward; any duration, which is
   *            taken in microseconds.
   * @return `true` once for each press held for `kDebounce` or longer, after
   *         the button was seen up; `false` at every other call. A button
   *         held at start up, or held on after a press, does not count again
   *         until it was up.
   */
  template <typename Duration>
  bool Update(bool down, Duration now) {
    if (!down) {
      m_bSeenUp = true;
      m_bDown = false;
      return false;
    }
    if (!m_bSeenUp) {
      return false;
    }
    const auto since = std::chrono::duration_cast<std::chrono::microseconds>(now);
    if (!m_bDown) {
      m_bDown = true;
      m_DownSince = since;
      return false;
    }
    if (since - m_DownSince >= kDebounce) {
      m_bSeenUp = false;
      return true;
    }
    return false;
  }

private:
  bool m_bSeenUp = false;                    ///< Whether the button was up since start up or the last press; `false` at the start.
  bool m_bDown = false;                      ///< Whether it is held now; `false` at the start.
  std::chrono::microseconds m_DownSince{0};  ///< Since when it is held; `0` at the start.
};

#endif  // PRVSLY_CORE_WATCH_POWER_BUTTON_HPP_
