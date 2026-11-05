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
 * off much later, and so is one to start the NeXT again with the F12 menu's
 * settings, which then wait for its next start. A request to restart the Pi
 * keeps waiting, and the Pi
 * restarts once the NeXT has switched itself off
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
  /// F12 menu changed while it ran (`emulator/previous/machine/requests.cpp`).
  StaysOn,
};

/** @brief A request for the Pi, waiting for the NeXT to switch itself off. */
class NextShutdown {
public:
  /// How long the NeXT has to switch itself off after its power key, in
  /// seconds: `120`. NeXTSTEP took 21 s from Turn It Off on next4; the rest
  /// is for a person to answer its panel, and an application's panel about
  /// unsaved documents.
  static constexpr double kWaitSeconds = 120.0;

  /**
   * @brief Asks for the Pi to switch off or restart once the NeXT has
   *        switched itself off; the NeXT's power key is then to be pressed,
   *        which asks again where the NeXT's panel was cancelled.
   * @param power What the Pi does; replaces a request waiting.
   * @param now The time, in seconds, on a clock that only goes forward; the
   *        wait starts from it.
   */
  void Ask(PiPower power, double now);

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
   *         more have passed since the last `Ask()`: `PiPower::Off` and
   *         `PiPower::StaysOn` are then dropped, and `PiPower::Restart`
   *         keeps waiting for `SwitchedOff()`. None otherwise, and without a
   *         request.
   */
  std::optional<PiPower> LapsedAt(double now);

  /**
   * @brief Whether a request waits.
   * @return `true` from `Ask()` until the NeXT switched itself off, or until
   *         the wait ran out for `PiPower::Off` or `PiPower::StaysOn`;
   *         `false` otherwise.
   */
  [[nodiscard]] bool Waiting() const { return m_Power.has_value(); }

private:
  std::optional<PiPower> m_Power{};  ///< The request waiting; none at the start.
  double m_fAsked = 0.0;             ///< When it was asked, in seconds; `0` at the start.
  /// Whether `LapsedAt()` has told of the request's lapse: `false` at the
  /// start and from each `Ask()`, `true` once it has, so a restart that
  /// keeps waiting lapses only once.
  bool m_bLapsed = false;
};

}  // namespace prvsly::next

#endif  // PRVSLY_CORE_NEXT_NEXT_SHUTDOWN_HPP_
