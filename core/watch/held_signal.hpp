/**
 * @file held_signal.hpp
 * @brief A signal read now and then that counts once it has been held for a
 *        time, and only after it was seen released.
 *
 * A signal held at start up, or held on after it counted, doesn't count again
 * until it was released. The Pi 5's power button counts as a press this way
 * (`kPi5PowerButtonDebounce`, `boards/raspberry-pi/kernel/pi5_power_button.hpp`),
 * and HDMI's display counts as gone (`kDisplayGoneHold`,
 * `boards/raspberry-pi/sound/sound_output.hpp`).
 *
 * Pure, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_WATCH_HELD_SIGNAL_HPP_
#define PRVSLY_CORE_WATCH_HELD_SIGNAL_HPP_

#include <chrono>

/**
 * @brief A signal read now and then, as events that each need it held for a
 *        time.
 *
 * The kernel reads one on core 0 between interrupts (`Kernel::Run` in
 * `boards/raspberry-pi/kernel/pi_kernel.cpp`): the Pi 5's power button, whose
 * press logs `"Power button: Shut Down"` and asks for the Pi to switch off,
 * and the display of the HDMI port the sound plays on, whose loss moves the
 * sound on (`Pi4Sound::FollowDisplay()`).
 */
class HeldSignal {
public:
  /**
   * @brief A signal that counts once it has been held for @p hold.
   * @param hold How long it has to be held, any duration, taken in
   *        microseconds. A shorter time lets a bounce count; a longer one
   *        ignores a short hold.
   */
  template <typename Duration>
  explicit constexpr HeldSignal(Duration hold) : m_Hold(std::chrono::duration_cast<std::chrono::microseconds>(hold)) {}

  /**
   * @brief Takes the signal's state at a time.
   * @param held `true` while the signal is held, `false` while it is released.
   * @param now When, on a clock that only goes forward; any duration, which is
   *            taken in microseconds.
   * @return `true` once for each hold of the time given at construction or
   *         longer, after the signal was seen released; `false` at every other
   *         call. A signal held at start up, or held on after it counted, does
   *         not count again until it was released.
   */
  template <typename Duration>
  bool Update(bool held, Duration now) {
    if (!held) {
      m_bSeenReleased = true;
      m_bHeld = false;
      return false;
    }
    if (!m_bSeenReleased) {
      return false;
    }
    const auto since = std::chrono::duration_cast<std::chrono::microseconds>(now);
    if (!m_bHeld) {
      m_bHeld = true;
      m_HeldSince = since;
      return false;
    }
    if (since - m_HeldSince >= m_Hold) {
      m_bSeenReleased = false;
      return true;
    }
    return false;
  }

private:
  std::chrono::microseconds m_Hold;          ///< How long the signal has to be held, as constructed.
  bool m_bSeenReleased = false;              ///< Whether it was released since start up or it last counted; `false` at the start.
  bool m_bHeld = false;                      ///< Whether it is held now; `false` at the start.
  std::chrono::microseconds m_HeldSince{0};  ///< Since when it is held; `0` at the start.
};

#endif  // PRVSLY_CORE_WATCH_HELD_SIGNAL_HPP_
