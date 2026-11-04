/**
 * @file event_stream.hpp
 * @brief The events one browser is sent over a stream that stays open: what a live monitor of the machine is fed with.
 *
 * A route opens a stream with `Answer::OpenStream()`. The connection sends the
 * head and then asks the stream at every step of the server whether an event
 * is due, and sends the one it writes. The stream belongs to the route, not to
 * the answer or the connection, and outlives the connection; the connection
 * tells it when it ends, so the route can hand it to another browser.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_EVENT_STREAM_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_EVENT_STREAM_HPP_

#include <cstddef>
#include <span>

namespace prvsly::admin {

/// The bytes of one event `EventStream::Next()` may write: `1024`. An event that does not fit is not written.
inline constexpr std::size_t kEventBytesMax = 1024;

/** @brief The events one browser is sent over one open stream. */
class EventStream {
public:
  EventStream() = default;
  EventStream(const EventStream &) = delete;
  EventStream &operator=(const EventStream &) = delete;
  EventStream(EventStream &&) = delete;
  EventStream &operator=(EventStream &&) = delete;
  virtual ~EventStream() = default;

  /**
   * @brief Writes the next event that is due, as `http::WriteEvent()` writes one: `event: <kind>`, `data: <one line>`, and a blank line.
   * @param now The time in seconds on the server's clock.
   * @param out Room for one event: `kEventBytesMax` bytes.
   * @return The bytes written, from `1` to the size of @p out; `0` if no event is due now, and then nothing is written.
   */
  [[nodiscard]] virtual std::size_t Next(double now, std::span<char> out) = 0;

  /**
   * @brief Takes note that the connection of this stream has ended: the peer is gone, a write came too late, or the server is closing.
   *
   * The connection calls it exactly once, when it is destroyed, whether or not
   * it sent a byte. After it the stream may be handed to another browser.
   */
  virtual void Ended() = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_EVENT_STREAM_HPP_
