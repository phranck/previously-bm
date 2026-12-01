/**
 * @file plug_watch.hpp
 * @brief Which of several ports a cable was plugged into, once it has stayed
 *        plugged for a time.
 *
 * Each port's line counts as `HeldSignal` (`held_signal.hpp`) counts a held
 * signal: once it has been held for the hold time, and only after it was
 * seen released. A cable plugged in before start up therefore never counts,
 * and a contact that bounces as the cable goes in counts once. The Pi's
 * kernel watches its HDMI ports' `HOTPLUG` lines this way
 * (`HostAv::WatchDisplays()` in `boards/raspberry-pi/kernel/host_av.hpp`).
 *
 * Pure, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_WATCH_PLUG_WATCH_HPP_
#define PRVSLY_CORE_WATCH_PLUG_WATCH_HPP_

#include "core/watch/held_signal.hpp"

#include <array>
#include <chrono>
#include <cstddef>
#include <optional>
#include <utility>

/**
 * @brief The plug lines of @p Ports ports, read now and then, as the port a
 *        cable came into.
 * @tparam Ports How many ports, more than `0`.
 */
template <std::size_t Ports>
class PlugWatch {
public:
  /**
   * @brief Ports none of which has counted yet.
   * @param hold How long a port's line has to be held before its plug counts,
   *        any duration, taken in microseconds.
   */
  template <typename Duration>
  explicit constexpr PlugWatch(Duration hold) : m_Lines(Lines(hold)) {}

  /**
   * @brief Takes the ports' lines at a time.
   * @param plugged For each port, `true` while its line says a cable is in.
   * @param now When, on a clock that only goes forward; any duration, which is
   *        taken in microseconds.
   * @return The port, from `0`, whose plug counts at this call; the lowest of
   *         them where several count at once. `std::nullopt` while none
   *         counts. Every port's line is taken either way.
   */
  template <typename Duration>
  std::optional<unsigned> Update(const std::array<bool, Ports> &plugged, Duration now) {
    std::optional<unsigned> came;
    for (std::size_t port = 0; port < Ports; ++port) {
      if (m_Lines.at(port).Update(plugged.at(port), now) && !came) {
        came = static_cast<unsigned>(port);
      }
    }
    return came;
  }

private:
  /**
   * @brief Every port's line with the same hold.
   * @param hold The hold, as the constructor takes it.
   * @return The lines.
   */
  template <typename Duration>
  static constexpr std::array<HeldSignal, Ports> Lines(Duration hold) {
    return [&]<std::size_t... Index>(std::index_sequence<Index...>) {
      return std::array<HeldSignal, Ports>{((void)Index, HeldSignal{hold})...};
    }(std::make_index_sequence<Ports>{});
  }

  /// Each port's line, held for the constructor's hold; none counted at the
  /// start.
  std::array<HeldSignal, Ports> m_Lines;
};

#endif  // PRVSLY_CORE_WATCH_PLUG_WATCH_HPP_
