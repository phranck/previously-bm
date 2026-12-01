/**
 * @file display_plan.hpp
 * @brief Which HDMI port the console's picture and the cube's own display
 *        take as displays come and go: `PlanConsole()`, `PlanSecond()`.
 *
 * A display that shows the console's picture keeps it when another display
 * comes into another port; the picture moves only once its own display is
 * gone, or when a display comes while it is shown on none. The cube's own
 * display, where the board shows one, goes on the plugged port the console
 * doesn't take. The Pi's kernel asks this as displays come and go
 * (`Pi4Video::TakeDisplays()` in `boards/raspberry-pi/picture/video_output.cpp`)
 * and takes each port it names through `TakePort()`
 * (`core/picture/take_port.hpp`).
 *
 * Pure, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_WATCH_DISPLAY_PLAN_HPP_
#define PRVSLY_CORE_WATCH_DISPLAY_PLAN_HPP_

#include <array>
#include <cstddef>
#include <optional>

/**
 * @brief The port the picture takes as a display comes into a port.
 * @tparam Ports How many ports, more than `0`.
 * @param shown The port the picture is shown on now, from `0`;
 *        `std::nullopt` while it is shown on none.
 * @param came The port, from `0`, a display came into.
 * @param plugged For each port, `true` while a display is plugged into it.
 * @return @p came, where the picture is shown on no port, on @p came itself
 *         or on a port without a display; `std::nullopt` where it stays on
 *         @p shown, another port a display is still plugged into.
 */
template <std::size_t Ports>
constexpr std::optional<unsigned> PortToShow(std::optional<unsigned> shown, unsigned came,
                                             const std::array<bool, Ports> &plugged) {
  if (shown && *shown != came && *shown < Ports && plugged.at(*shown)) {
    return std::nullopt;
  }
  return came;
}

/**
 * @brief The first port other than one that a display is plugged into.
 * @tparam Ports How many ports, more than `0`.
 * @param port The port, from `0`, to leave out.
 * @param plugged For each port, `true` while a display is plugged into it.
 * @return The lowest such port, from `0`; `std::nullopt` where no other port
 *         has a display.
 */
template <std::size_t Ports>
constexpr std::optional<unsigned> OtherPluggedPort(unsigned port, const std::array<bool, Ports> &plugged) {
  for (unsigned other = 0; other < Ports; other++) {
    if (other != port && plugged.at(other)) {
      return other;
    }
  }
  return std::nullopt;
}

/** @brief The displays that came and went since the last look. */
struct DisplayChange {
  /// The port, from `0`, a display came into; `std::nullopt`, none, by
  /// default.
  std::optional<unsigned> came{};
  /// The port, from `0`, a display went from; `std::nullopt`, none, by
  /// default.
  std::optional<unsigned> went{};
};

/** @brief What becomes of the console's picture after a `DisplayChange`. */
struct ConsolePlan {
  /// The port, from `0`, the console is taken anew on, its mode set and its
  /// picture placed; `std::nullopt`, by default, where it stays as it is.
  std::optional<unsigned> take{};
  /// The port, from `0`, the console leaves because its display went, for
  /// the log; `std::nullopt`, by default, where it leaves none.
  std::optional<unsigned> left{};
  /// The port, from `0`, the console stays on although a display came into
  /// another, for the log; `std::nullopt`, by default, where it doesn't.
  std::optional<unsigned> kept{};
};

/**
 * @brief Where the console's picture goes after displays came and went.
 *
 * A display gone from the console's port sends the picture to another port
 * with a display, if there is one. A display that came then takes it, as
 * `PortToShow()` says, the same port plugged in again included, which is
 * taken anew for its display's own mode.
 *
 * @tparam Ports How many ports, more than `0`.
 * @param shown The port the console is shown on now, from `0`;
 *        `std::nullopt` while it is shown on none, as after a start without
 *        a display.
 * @param change The displays that came and went.
 * @param plugged For each port, `true` while a display is plugged into it.
 * @return The port to take, and the ports to log.
 */
template <std::size_t Ports>
constexpr ConsolePlan PlanConsole(std::optional<unsigned> shown, const DisplayChange &change,
                                  const std::array<bool, Ports> &plugged) {
  ConsolePlan plan{};
  std::optional<unsigned> console = shown;
  if (change.went && console == change.went) {
    const std::optional<unsigned> other = OtherPluggedPort(*change.went, plugged);
    if (other) {
      plan.take = other;
      plan.left = change.went;
      console = other;
    }
  }
  if (change.came) {
    if (PortToShow(console, *change.came, plugged)) {
      plan.take = change.came;
    } else {
      plan.kept = console;
    }
  }
  return plan;
}

/** @brief What becomes of the cube's own display. */
enum class SecondStep {
  /// It stays on the port it is shown on.
  Keep,
  /// It is taken anew on `SecondPlan::port`, its mode set and its picture
  /// placed.
  Show,
  /// It is shown on no port.
  Release,
};

/** @brief What becomes of the cube's own display, and where. */
struct SecondPlan {
  SecondStep step = SecondStep::Release;  ///< What becomes of it; `SecondStep::Release` by default.
  /// The port, from `0`, for `SecondStep::Show`; `0`, unused, otherwise.
  unsigned port = 0;
};

/** @brief The state the cube's own display is planned from. */
template <std::size_t Ports>
struct SecondState {
  /// The port the console is shown on, from `0`; `std::nullopt`, by
  /// default, while it is shown on none.
  std::optional<unsigned> console{};
  /// The port the cube's display is shown on, from `0`; `std::nullopt`, by
  /// default, while it is shown on none.
  std::optional<unsigned> shown{};
  /// The port, from `0`, a display just came into, which is taken anew
  /// though the cube's display is shown on it; `std::nullopt`, by default,
  /// none.
  std::optional<unsigned> came{};
  /// Whether the emulator opened the cube's display; `false` by default.
  bool opened = false;
  /// Whether the console's port can show a second screen beside it, as on a
  /// Pi 5; `false` by default.
  bool two_screens = false;
  /// For each port, `true` while a display is plugged into it; none by
  /// default.
  std::array<bool, Ports> plugged{};
};

/**
 * @brief Where the cube's own display goes.
 *
 * It goes on the plugged port the console doesn't take, while the emulator
 * has it open and the board shows two screens; it is taken anew where the
 * port changes or its display just came.
 *
 * @tparam Ports How many ports, more than `0`.
 * @param state The console, the cube's display and the ports.
 * @return `SecondStep::Show` with the port, `SecondStep::Keep` where it
 *         stays, or `SecondStep::Release`.
 */
template <std::size_t Ports>
constexpr SecondPlan PlanSecond(const SecondState<Ports> &state) {
  if (!state.opened || !state.console || !state.two_screens) {
    return {};
  }
  const std::optional<unsigned> port = OtherPluggedPort(*state.console, state.plugged);
  if (!port) {
    return {};
  }
  if (state.shown == port && state.came != port) {
    return {.step = SecondStep::Keep, .port = 0};
  }
  return {.step = SecondStep::Show, .port = *port};
}

#endif  // PRVSLY_CORE_WATCH_DISPLAY_PLAN_HPP_
