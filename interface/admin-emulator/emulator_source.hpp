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
 * The NeXT's run comes as one moment (`Run()`), so whether it runs, how often
 * it started, the dialog it waits in and what NeXTSTEP shows never come from
 * two different times.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_EMULATOR_EMULATOR_SOURCE_HPP_
#define PRVSLY_INTERFACE_ADMIN_EMULATOR_EMULATOR_SOURCE_HPP_

#include "core/next/next_dialog.hpp"
#include "core/next/next_screen.hpp"
#include "core/png/png_writer.hpp"

#include <cstdint>
#include <optional>

namespace prvsly::admin {

/** @brief What the Pi itself is about to do, as the emulator announces it. */
enum class PowerUnderWay : std::uint8_t {
  /// Neither a restart nor a switching off is under way.
  kNone,
  /// The Pi restarts once the NeXT is off.
  kRestart,
  /// The Pi switches off once the NeXT is off.
  kOff,
};

/** @brief The NeXT's run at one moment, as `EmulatorSource::Run()` reads it. */
struct EmulatorRun {
  /// Whether the NeXT runs: `true` from its start until it switches itself
  /// off, is switched off or halts; `false` otherwise, and by default.
  bool running = false;
  /// Whether the emulator can switch the NeXT on, which the status calls
  /// `console_active`: `true` while Previous runs; `false` before its first
  /// start and once it stopped for good, when switching on would do nothing,
  /// and by default.
  bool ready = false;
  /// How often the NeXT has started, from `0`, the default, up; it grows with
  /// every start, whoever switched the NeXT on.
  std::uint32_t starts = 0;
  /// Whole seconds since the NeXT last started; none while it does not run,
  /// which is the default.
  std::optional<std::uint32_t> uptime{};
  /// The dialog the NeXT waits in; `next::Dialog::Starting` by default.
  next::Dialog dialog = next::Dialog::Starting;
  /// Which of the pictures a test waits for NeXTSTEP shows: its Workspace, its
  /// Power panel, or neither, as the emulator last saw it in the NeXT's
  /// picture, which it looks at once a second while the NeXT runs;
  /// `next::Screen::Other`, neither, by default.
  next::Screen screen = next::Screen::Other;
  /// Whether the Pi is about to restart or switch off, from the moment that
  /// was asked for until the Pi goes down or it is taken back, which the
  /// status calls `power`; `PowerUnderWay::kNone` by default.
  PowerUnderWay power = PowerUnderWay::kNone;
};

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
   * @brief The NeXT's run now, every part of it from one moment.
   * @return Whether it runs, whether it can be switched on, its starts, its
   *         running seconds, the dialog it waits in and what NeXTSTEP shows.
   */
  [[nodiscard]] virtual EmulatorRun Run() const = 0;

  /**
   * @brief Whether the NeXT runs.
   * @return `EmulatorRun::running` of `Run()`.
   */
  [[nodiscard]] bool Running() const { return Run().running; }

  /**
   * @brief Whether the emulator can switch the NeXT on.
   * @return `EmulatorRun::ready` of `Run()`.
   */
  [[nodiscard]] bool Ready() const { return Run().ready; }

  /**
   * @brief How often the NeXT has started.
   * @return `EmulatorRun::starts` of `Run()`.
   */
  [[nodiscard]] std::uint32_t Starts() const { return Run().starts; }

  /**
   * @brief How long the NeXT has been running.
   * @return `EmulatorRun::uptime` of `Run()`.
   */
  [[nodiscard]] std::optional<std::uint32_t> UptimeSeconds() const { return Run().uptime; }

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
   * @brief Starts the NeXT with the settings `previous.cfg` holds now, the way the Control Board's settings start it: NeXTSTEP is shut down first where it runs, and the Pi restarts where the NeXT does not run.
   * @return `true` once that is asked for; `false` if the emulator cannot do it.
   */
  virtual bool StartWithFileSettings() = 0;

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
