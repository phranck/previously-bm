/**
 * @file next_shutdown.hpp
 * @brief The Pi's switching off or restart, held while the NeXT shuts down.
 *
 * While the NeXT runs, a request to switch the Pi off or restart it presses
 * the NeXT's power key, and the NeXT asks itself: NeXTSTEP in its Power panel,
 * "Do you really want to turn off the computer?", answered with Turn It Off,
 * and the ROM monitor with "really power down?", answered with y. NeXTSTEP
 * then shuts down cleanly, which took 21 s on next4, and the NeXT switches
 * itself off; that is when the Pi switches off or restarts. Cancelled, or
 * not answered at all, the request lapses after `kWaitSeconds`. A request to
 * switch the Pi off is then dropped, so a NeXT used on doesn't switch the Pi
 * off much later. A request to restart the Pi, and one to start the NeXT again
 * with the Control Board's settings, keep waiting: the Pi restarts, or the NeXT
 * starts with those settings, once the NeXT has switched itself off
 * (`emulator/previous/machine/requests.cpp`).
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NEXT_NEXT_SHUTDOWN_HPP_
#define PRVSLY_CORE_NEXT_NEXT_SHUTDOWN_HPP_

#include <cstdint>
#include <optional>

namespace prvsly::next {

/** @brief What the Pi does once the NeXT has switched itself off. */
enum class PiPower : std::uint8_t {
  Off,      ///< It switches off; the default.
  Restart,  ///< It restarts.
  /// It stays on, and the NeXT starts again at once, with the settings the
  /// Control Board changed while it ran (`emulator/previous/machine/requests.cpp`).
  StaysOn,
};

/** @brief Who answers NeXTSTEP's Power panel that a request's power key raises. */
enum class PanelAnswer : std::uint8_t {
  /// The person at the Pi, who pressed the power key or the Pi's power
  /// button and may still cancel; the default.
  Person,
  /// The requests, with Return, since the person already chose in the F12
  /// menu or the admin (`emulator/previous/machine/requests.cpp`).
  Requests,
};

/** @brief A request for the Pi, waiting for the NeXT to switch itself off. */
class NextShutdown {
public:
  /// How long the NeXT has to switch itself off after its power key, in
  /// seconds: `120`. NeXTSTEP took 21 s from Turn It Off on next4; the rest
  /// is for a person to answer its panel, and an application's panel about
  /// unsaved documents.
  static constexpr double kWaitSeconds = 120.0;
  /// How often NeXTSTEP's Power panel is looked for while a request waits, in
  /// seconds: `0.5`. NeXTSTEP raised the panel three seconds after the power
  /// key on a Pi 5 (`interface/admin-emulator/kiosk.hpp`), and each look reads
  /// the whole screen.
  static constexpr double kPanelLookSeconds = 0.5;
  /// How long nobody looks after the panel was answered, in seconds: `5.0`,
  /// longer than NeXTSTEP takes to take the panel down, so one panel gets one
  /// Return.
  static constexpr double kPanelAnswerGapSeconds = 5.0;

  /**
   * @brief Asks for the Pi to switch off or restart once the NeXT has
   *        switched itself off; the NeXT's power key is then to be pressed,
   *        which asks again where the NeXT's panel was cancelled.
   * @param power What the Pi does; replaces a request waiting.
   * @param now The time, in seconds, on a clock that only goes forward; the
   *        wait starts from it.
   * @param answer Who answers the Power panel; the person by default.
   */
  void Ask(PiPower power, double now, PanelAnswer answer = PanelAnswer::Person);

  /**
   * @brief The NeXT has switched itself off.
   * @return What the Pi does now, and the request is done; none if no
   *         request waited.
   */
  std::optional<PiPower> SwitchedOff();

  /**
   * @brief Whether the wait ran out.
   * @param now The time, as `Ask()` takes it.
   * @return The request whose wait ran out, once, when `kWaitSeconds` or
   *         more have passed since the last `Ask()`: `PiPower::Off` is then
   *         dropped, and `PiPower::Restart` and `PiPower::StaysOn` keep
   *         waiting for `SwitchedOff()`. None otherwise, and without a
   *         request.
   */
  std::optional<PiPower> LapsedAt(double now);

  /**
   * @brief Whether a request waits.
   * @return `true` from `Ask()` until the NeXT switched itself off, or until
   *         the wait ran out for `PiPower::Off`; `false` otherwise.
   */
  [[nodiscard]] bool Waiting() const { return m_Power.has_value(); }

  /**
   * @brief Whether NeXTSTEP's Power panel is to be looked for now, which the
   *        power key of this request raised; a `true` counts as the look.
   * @param now The time, as `Ask()` takes it.
   * @return `true` while a request the requests answer for waits
   *         (`PanelAnswer::Requests`), at its `Ask()` and then every
   *         `kPanelLookSeconds`, but not within `kPanelAnswerGapSeconds` of
   *         `PanelAnswered()`; `false` otherwise, and always for a person's.
   */
  [[nodiscard]] bool PanelLookDue(double now);

  /**
   * @brief Notes that the Power panel was answered.
   * @param now The time, as `Ask()` takes it.
   */
  void PanelAnswered(double now);

private:
  std::optional<PiPower> m_Power{};  ///< The request waiting; none at the start.
  double m_fAsked = 0.0;             ///< When it was asked, in seconds; `0` at the start.
  /// Who answers its Power panel; the person at the start.
  PanelAnswer m_Answer = PanelAnswer::Person;
  /// When the panel was last looked for, in seconds; none at the start and
  /// from each `Ask()`, so the first look comes at once.
  std::optional<double> m_Looked{};
  /// When the panel was last answered, in seconds; none at the start and
  /// from each `Ask()`.
  std::optional<double> m_Answered{};
  /// Whether `LapsedAt()` has told of the request's lapse: `false` at the
  /// start and from each `Ask()`, `true` once it has, so a restart that
  /// keeps waiting lapses only once.
  bool m_bLapsed = false;
};

}  // namespace prvsly::next

#endif  // PRVSLY_CORE_NEXT_NEXT_SHUTDOWN_HPP_
