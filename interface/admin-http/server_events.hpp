/**
 * @file server_events.hpp
 * @brief The bytes of a Server-Sent Events stream.
 *
 * A stream starts with the time a browser waits before it connects again, and
 * goes on with events, each of a kind and carrying one line of data. Both
 * are written into a buffer the caller owns; one that does not fit is not
 * written at all. Pure, so `server_events_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_HTTP_SERVER_EVENTS_HPP_
#define PRVSLY_INTERFACE_ADMIN_HTTP_SERVER_EVENTS_HPP_

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::http {

/// The `Content-Type` of a stream: `text/event-stream`.
inline constexpr std::string_view kEventStreamType = "text/event-stream";

/// How long a browser waits before it connects a stream again, in milliseconds: `2000`.
inline constexpr std::uint32_t kEventRetryMilliseconds = 2000;

/**
 * @brief Writes the line that sets the time before a browser reconnects.
 * @param milliseconds The wait, any value; `kEventRetryMilliseconds` is the admin's.
 * @param out Where the line goes.
 * @return The bytes written, `retry: <milliseconds>` and a blank line; `0` if
 *         they do not fit @p out, with nothing written.
 */
[[nodiscard]] std::size_t WriteEventRetry(std::uint32_t milliseconds, std::span<char> out);

/**
 * @brief Writes one event.
 * @param kind The event's kind: a name without a line end.
 * @param data The event's data: one line without a line end, such as a JSON object.
 * @param out Where the event goes.
 * @return The bytes written, `event: <kind>`, `data: <data>` and a blank line;
 *         `0` if they do not fit @p out or if @p kind or @p data holds a
 *         line end, with nothing written.
 */
[[nodiscard]] std::size_t WriteEvent(std::string_view kind, std::string_view data, std::span<char> out);

}  // namespace prvsly::http

#endif  // PRVSLY_INTERFACE_ADMIN_HTTP_SERVER_EVENTS_HPP_
