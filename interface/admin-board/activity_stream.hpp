/**
 * @file activity_stream.hpp
 * @brief The stream Activity Monitor listens to: `rest` every half second, `cores` five times a second.
 *
 * Two kinds of event on the one stream, because a stream holds a place of the
 * few the admin keeps open, and two per window would halve how many browsers
 * can watch. The first event is `rest`, so the window knows the board before it
 * draws a core. Each stream has a sampler of its own, so its figures are about
 * the time since it last sent, whoever else is asking. Pure, so
 * `activity_routes_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_BOARD_ACTIVITY_STREAM_HPP_
#define PRVSLY_INTERFACE_ADMIN_BOARD_ACTIVITY_STREAM_HPP_

#include "interface/admin-access/source_address.hpp"
#include "interface/admin-board/activity_sampler.hpp"
#include "interface/admin-board/board_source.hpp"
#include "interface/admin-board/load_average.hpp"
#include "interface/admin-frame/event_stream.hpp"
#include "interface/admin-frame/platform.hpp"
#include "interface/admin-frame/stream_count.hpp"

#include <cstddef>
#include <span>
#include <string_view>

namespace prvsly::admin {

/// How often a stream sends everything but the cores, in seconds: `0.5`.
inline constexpr double kRestEverySeconds = 0.5;

/// How often a stream sends what the cores are doing, in seconds: `0.2`, five times a second.
inline constexpr double kCoresEverySeconds = 0.2;

/// The kind of the event that carries everything but the cores.
inline constexpr std::string_view kEventRest = "rest";

/// The kind of the event that carries what the cores are doing.
inline constexpr std::string_view kEventCores = "cores";

/** @brief What a stream reads its figures from, and whose place it gives back. */
struct StreamSources {
  const Platform *platform = nullptr;   ///< The machine, for its description; never null once given.
  const BoardSource *board = nullptr;   ///< The board, for the rest; never null once given.
  const LoadAverage *load = nullptr;    ///< The load, which is kept up to date elsewhere; never null once given.
  StreamCount *count = nullptr;         ///< Where the stream's place is given back; never null once given.
  SourceAddress source = 0;             ///< Where the browser comes from, whose place `Ended()` gives back; `0` by default.
};

/** @brief The events one browser is sent for as long as it listens to the activity of the board. */
class ActivityStream final : public EventStream {
public:
  /**
   * @brief Whether the stream is in use.
   * @return `true` from `Open()` until `Ended()`; `false` by default.
   */
  [[nodiscard]] bool InUse() const { return m_bInUse; }

  /**
   * @brief Starts the stream for a browser; the first event is due at once.
   * @param sources What it reads from, and the source whose place it gives back; the readings outlive the stream.
   * @param now The time in seconds on the server's clock.
   */
  void Open(const StreamSources &sources, double now);

  /**
   * @brief Writes the next event that is due.
   * @param now The time in seconds on the server's clock.
   * @param out Room for one event.
   * @return The bytes of one event (`rest` before `cores` where both are due), or `0` if none is due or the stream is not in use.
   */
  [[nodiscard]] std::size_t Next(double now, std::span<char> out) override;

  /** @brief Gives the stream's place back and frees the stream for another browser. */
  void Ended() override;

private:
  /** @brief When a kind of event is due: every so often, at the pace it keeps. */
  class Rhythm {
  public:
    /** @brief A rhythm. @param every The seconds between two events of the kind. */
    explicit Rhythm(double every) : m_Every(every) {}

    /** @brief Makes the next event due at once. @param now The time in seconds on the server's clock. */
    void Restart(double now) { m_Due = now; }

    /** @brief Whether an event is due. @param now The time in seconds on the server's clock. @return `true` from the due time on. */
    [[nodiscard]] bool IsDue(double now) const { return now >= m_Due; }

    /**
     * @brief Notes that an event was sent.
     * @param now The time in seconds on the server's clock.
     *
     * The next one is due one interval after the one that was due, so a
     * steady stream keeps its pace and does not drift by the step the server
     * moves in. One that fell behind is due one interval from now, so it does
     * not send a burst to catch up.
     */
    void Sent(double now) {
      const double next = m_Due + m_Every;
      m_Due = next > now ? next : now + m_Every;
    }

  private:
    double m_Every;       ///< The seconds between two events.
    double m_Due = 0.0;   ///< The time the next event is due; `0.0` by default.
  };

  StreamSources m_Sources;                    ///< What the stream reads from; empty until `Open()`.
  ActivitySampler m_Sampler;                  ///< The stream's own sampler, so its figures are about the time since it last sent.
  Rhythm m_Rest{kRestEverySeconds};           ///< When `rest` is due.
  Rhythm m_Cores{kCoresEverySeconds};         ///< When `cores` is due.
  bool m_bInUse = false;                      ///< Whether a browser is listening; `false` by default.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_BOARD_ACTIVITY_STREAM_HPP_
