/**
 * @file port_to_show.hpp
 * @brief Whether the picture moves to a display that came: `PortToShow()`.
 *
 * A display that shows the picture keeps it when another display comes into
 * another port; the picture moves only once its own display is gone. The
 * Pi's kernel asks this as a display comes (`Pi4Video::TakeDisplays()` in
 * `boards/raspberry-pi/picture/video_output.cpp`).
 *
 * Pure, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_WATCH_PORT_TO_SHOW_HPP_
#define PRVSLY_CORE_WATCH_PORT_TO_SHOW_HPP_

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

#endif  // PRVSLY_CORE_WATCH_PORT_TO_SHOW_HPP_
