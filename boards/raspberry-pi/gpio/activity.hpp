/**
 * @file activity.hpp
 * @brief A GPIO output that shows short activity events as visible pulses.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_GPIO_ACTIVITY_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_GPIO_ACTIVITY_HPP_

#include <circle/gpiopin.h>

#include <atomic>
#include <chrono>

namespace prvsly {

/**
 * @brief An activity LED on one GPIO, triggered from another core.
 *
 * `Start()` and `Update()` run on core 0. `Trigger()` may run on emulator core
 * 1 and only sets an atomic flag. Core 0 alone writes Circle's pin, as
 * Circle's multicore rules require. Events that arrive during a pulse extend
 * it, so sustained activity keeps the LED on.
 */
class GpioActivity {
public:
  /// How long an event keeps the output on: `30` ms, long enough to see.
  static constexpr std::chrono::milliseconds kPulse{30};

  /// @brief Leaves the output disabled and no GPIO assigned.
  GpioActivity() = default;
  GpioActivity(const GpioActivity &) = delete;
  GpioActivity &operator=(const GpioActivity &) = delete;
  GpioActivity(GpioActivity &&) = delete;
  GpioActivity &operator=(GpioActivity &&) = delete;
  /// @brief Leaves the pin to Circle's destructor; the kernel never destroys it.
  ~GpioActivity() = default;

  /**
   * @brief Assigns a pin as a low output; core 0, before the emulator starts.
   * @param pin The BCM GPIO number, from `0` to `GPIO_PINS` less one.
   * @return `true` once started; `false` for an invalid pin or if started already.
   */
  bool Start(unsigned pin);

  /** @brief Notes one activity event; any core, without waiting or touching GPIO. */
  void Trigger() { m_Triggered.store(true, std::memory_order_release); }

  /**
   * @brief Applies pending activity and expires the pulse; core 0 only.
   * @param now The current monotonic time, in any `std::chrono` duration.
   */
  template <typename Duration>
  void Update(Duration now) {
    const auto at = std::chrono::duration_cast<std::chrono::microseconds>(now);
    if (m_Triggered.exchange(false, std::memory_order_acq_rel)) {
      m_OffAt = at + kPulse;
    }
    if (!m_bStarted) {
      return;
    }
    const bool on = at < m_OffAt;
    if (on == m_bOn) {
      return;
    }
    m_Pin.Write(on ? HIGH : LOW);
    m_bOn = on;
  }

private:
  /// The Circle output, unassigned until `Start()`; core 0 only after construction.
  CGPIOPin m_Pin;
  /// Whether an event waits or arrived during the current pulse; written by core 1 and taken by core 0.
  std::atomic<bool> m_Triggered{false};
  /// When the current pulse ends; core 0 only.
  std::chrono::microseconds m_OffAt{0};
  /// Whether `Start()` assigned the pin; core 0 only.
  bool m_bStarted = false;
  /// The level last written; core 0 only.
  bool m_bOn = false;
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_GPIO_ACTIVITY_HPP_
