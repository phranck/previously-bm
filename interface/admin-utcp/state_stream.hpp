/**
 * @file state_stream.hpp
 * @brief The stream of `GET /api/test/events`: the NeXT's run state once at the start, and again whenever it changes.
 *
 * A test or an agent on another machine learns of a change the moment it
 * happens, instead of asking for the state again and again. The stream looks
 * at the run state (`system_state.hpp`) ten times a second and sends an event
 * of kind `state` only when what it writes differs from what it sent last.
 * The clocks are left out of it, since they change every second and would
 * make every second an event. `system_routes_test.cpp` tests it on the host,
 * with the kernel and Previous standing in.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_UTCP_STATE_STREAM_HPP_
#define PRVSLY_INTERFACE_ADMIN_UTCP_STATE_STREAM_HPP_

#include "interface/admin-access/source_address.hpp"
#include "interface/admin-emulator/emulator_source.hpp"
#include "interface/admin-frame/event_stream.hpp"
#include "interface/admin-frame/platform.hpp"
#include "interface/admin-frame/rhythm.hpp"
#include "interface/admin-frame/stream_count.hpp"

#include <array>
#include <cstddef>
#include <span>
#include <string_view>

namespace prvsly::admin {

/// How often a state stream looks at the run state, in seconds: `0.1`, ten times a second.
inline constexpr double kStateCheckEverySeconds = 0.1;

/// The kind of the event that carries the run state: `state`.
inline constexpr std::string_view kEventState = "state";

/** @brief What a state stream reads the run state from, and whose place it gives back. */
struct StateSources {
  const Platform *platform = nullptr;        ///< The kernel, for its build and start; never null once given.
  const EmulatorSource *emulator = nullptr;  ///< Previous, for what the NeXT is doing; never null once given.
  StreamCount *count = nullptr;              ///< Where the stream's place is given back; never null once given.
  SourceAddress source = 0;                  ///< Where the browser comes from, whose place `Ended()` gives back; `0` by default.
};

/** @brief The events one browser is sent for as long as it watches the NeXT's run state. */
class StateStream final : public EventStream {
public:
  /**
   * @brief Whether the stream is in use.
   * @return `true` from `Open()` until `Ended()`; `false` by default.
   */
  [[nodiscard]] bool InUse() const { return m_bInUse; }

  /**
   * @brief Starts the stream for a browser; the first event is due at once.
   * @param sources What it reads from, and the source whose place it gives back; the kernel and Previous outlive the stream.
   * @param now The time in seconds on the server's clock.
   */
  void Open(const StateSources &sources, double now);

  /**
   * @brief Writes an event of kind `kEventState` if the run state changed since the last one.
   *
   * It looks at most every `kStateCheckEverySeconds`. The event's data is the
   * run state without the clocks (`WriteRunStateWithoutClocks()`), and it is
   * sent only when those bytes differ from the last event's. The first look
   * after `Open()` always sends one.
   *
   * @param now The time in seconds on the server's clock.
   * @param out Room for one event.
   * @return The bytes of the event; `0` if no look is due, the state is as last sent, the event does not fit @p out, or the stream is not in use.
   */
  [[nodiscard]] std::size_t Next(double now, std::span<char> out) override;

  /** @brief Gives the stream's place back and frees the stream for another browser. */
  void Ended() override;

private:
  StateSources m_Sources;                   ///< What the stream reads from; empty until `Open()`.
  Rhythm m_Check{kStateCheckEverySeconds};  ///< When the next look at the run state is due.
  std::array<char, kEventBytesMax> m_Sent{};  ///< The data of the last event sent, `m_nSent` bytes of it; all `0` at the start.
  std::size_t m_nSent = 0;                  ///< The bytes of `m_Sent` in use; `0` before the first event, which no state is equal to, since every state writes an object.
  bool m_bInUse = false;                    ///< Whether a browser is watching; `false` by default.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_UTCP_STATE_STREAM_HPP_
