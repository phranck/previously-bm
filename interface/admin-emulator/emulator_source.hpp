/**
 * @file emulator_source.hpp
 * @brief What the admin asks of the emulator: whether the NeXT runs, its keys, switching it off and on, its screen, and a wait while it runs.
 *
 * The admin starts, stops and restarts the NeXT (`kiosk.hpp`) and takes a
 * picture of its screen (`emulator_routes.hpp`) through this and knows
 * nothing of Circle or of Previous. The Pi answers from the emulator it runs
 * (`boards/raspberry-pi/admin-emulator/pi_emulator.hpp`); a test and the
 * desktop admin from a stand-in whose state they set (`fixed_emulator.hpp`).
 *
 * In the kernel the emulator never ends: Previous runs for as long as the Pi
 * does, and what is switched on and off is the NeXT inside it, which then
 * waits for a key to be switched on again. "Running" means the NeXT runs.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_EMULATOR_EMULATOR_SOURCE_HPP_
#define PRVSLY_INTERFACE_ADMIN_EMULATOR_EMULATOR_SOURCE_HPP_

#include "core/png/png_writer.hpp"

#include <cstdint>
#include <optional>

namespace prvsly::admin {

/** @brief The emulator under the admin. */
class EmulatorSource {
public:
  EmulatorSource() = default;
  EmulatorSource(const EmulatorSource &) = delete;
  EmulatorSource &operator=(const EmulatorSource &) = delete;
  EmulatorSource(EmulatorSource &&) = delete;
  EmulatorSource &operator=(EmulatorSource &&) = delete;
  virtual ~EmulatorSource() = default;

  /**
   * @brief Whether the NeXT runs.
   * @return `true` from its start until it switches itself off, is switched off or halts; `false` otherwise.
   */
  [[nodiscard]] virtual bool Running() const = 0;

  /**
   * @brief Whether the emulator can switch the NeXT on, which the status calls `console_active`.
   * @return `true` while Previous runs; `false` before its first start and once it stopped for good, when switching on would do nothing.
   */
  [[nodiscard]] virtual bool Ready() const = 0;

  /**
   * @brief How often the NeXT has started.
   * @return The count, from `0` up; it grows with every start, whoever switched the NeXT on.
   */
  [[nodiscard]] virtual std::uint32_t Starts() const = 0;

  /**
   * @brief How long the NeXT has been running.
   * @return Whole seconds since it last started, or none while it does not run.
   */
  [[nodiscard]] virtual std::optional<std::uint32_t> UptimeSeconds() const = 0;

  /**
   * @brief Presses the NeXT's power key, which raises NeXTSTEP's Power panel.
   * @return `true` once the key is on its way; `false` if the NeXT does not run, and then nothing is pressed.
   */
  virtual bool PressPower() = 0;

  /**
   * @brief Asks to answer NeXTSTEP's recognized Power panel with its default
   *        button. Another window receives no key.
   * @return `true` once queued; `false` if the NeXT does not run.
   */
  virtual bool PressConfirm() = 0;

  /**
   * @brief Switches the NeXT off at once, without asking NeXTSTEP: for a NeXT that never came up.
   * @return `true` once that is asked for; `false` if the emulator cannot do it.
   */
  virtual bool SwitchOff() = 0;

  /**
   * @brief Switches a NeXT that does not run on again; it starts within a moment.
   * @return `true` once that is asked for; `false` if the emulator cannot do it.
   */
  virtual bool SwitchOn() = 0;

  /**
   * @brief A picture of what the NeXT's display shows now, taken at its next frame.
   * @return The picture, valid until the next call; none if no frame came or there is no display.
   */
  [[nodiscard]] virtual std::optional<png::RgbImage> Screen() = 0;

  /**
   * @brief Waits while the emulator runs: the NeXT goes on meanwhile, and so does whatever waits for a key.
   * @param seconds How long, more than `0`.
   */
  virtual void Wait(double seconds) = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_EMULATOR_EMULATOR_SOURCE_HPP_
