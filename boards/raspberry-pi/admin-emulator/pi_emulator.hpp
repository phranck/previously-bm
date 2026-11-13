/**
 * @file pi_emulator.hpp
 * @brief The emulator under the Pi's admin: the NeXT that Previous runs in the kernel, its keys, its screen, and a wait as a Circle task.
 *
 * The admin is a Circle task on core 1 and runs only while the emulator waits
 * for its next frame, so it reads the NeXT's state through the emulator's own
 * calls (`emulator/previous/machine/next_machine.h`) without atomics. Its
 * requests are atomic (`emulator/previous/machine/requests.cpp`): the power
 * key, switching off and on are requests the next tick or the NeXT's wait to
 * be switched on takes up, so only the emulator's thread fills the NeXT's key
 * queue (`next_input.h`). A picture of the screen is the display's capture
 * (`core/screenshot/screen_capture.hpp`), copied at the next frame.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_EMULATOR_PI_EMULATOR_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_EMULATOR_PI_EMULATOR_HPP_

#include "interface/admin-emulator/emulator_source.hpp"

#include <cstdint>
#include <optional>

namespace prvsly {

/** @brief The NeXT that the kernel's Previous runs. */
class PiEmulator final : public admin::EmulatorSource {
public:
  /**
   * @brief Whether the NeXT runs.
   * @return `prvsly_next_runs()`.
   */
  [[nodiscard]] bool Running() const override;

  /**
   * @brief Whether Previous can switch the NeXT on.
   * @return `prvsly_next_previous_runs()`.
   */
  [[nodiscard]] bool Ready() const override;

  /**
   * @brief How often the NeXT has started.
   * @return `prvsly_next_starts()`.
   */
  [[nodiscard]] std::uint32_t Starts() const override;

  /**
   * @brief How long the NeXT has been running.
   * @return The whole seconds since `prvsly_next_switched_on_at()`, rounded down; none while it does not run.
   */
  [[nodiscard]] std::optional<std::uint32_t> UptimeSeconds() const override;

  /**
   * @brief Asks for the NeXT's power key to be pressed at the emulator's next
   *        tick (`prvsly_next_request_power_key()`).
   * @return `true` once asked; `false` while the NeXT does not run, and then
   *         nothing is asked.
   */
  bool PressPower() override;

  /**
   * @brief Asks to answer the recognized Power panel at the emulator's next
   *        tick (`prvsly_next_request_panel_answer()`).
   * @return `true` once queued; `false` while the NeXT does not run.
   */
  bool PressConfirm() override;

  /**
   * @brief Asks for the NeXT to be switched off at once (`prvsly_next_request_switch_off()`).
   * @return `false` if Previous does not run, and then nothing is asked.
   */
  bool SwitchOff() override;

  /**
   * @brief Asks for the NeXT to start again (`prvsly_next_request_restart()`), which ends its wait to be switched on.
   * @return `false` if Previous does not run, and then nothing is asked.
   */
  bool SwitchOn() override;

  /**
   * @brief A picture of the display, taken at its next frame.
   * @return The capture's pixels (`ScreenCapture::Take()`), valid until the next picture taken; none if no frame came within `kCaptureWaitMs`.
   */
  [[nodiscard]] std::optional<png::RgbImage> Screen() override;

  /**
   * @brief Sleeps as a Circle task (`SleepAsATask()`), so the emulator and Circle's other tasks run meanwhile.
   * @param seconds How long, rounded down to whole milliseconds.
   */
  void Wait(double seconds) override;
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_EMULATOR_PI_EMULATOR_HPP_
