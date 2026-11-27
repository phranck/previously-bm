/**
 * @file response_head.hpp
 * @brief The head of an HTTP answer: status line, fields, length, and the blank line.
 *
 * An answer of the admin has a body of known length, so the head ends with
 * `Content-Length`, except for a `304`, which has no body, and an event
 * stream, whose body has no end. If the connection ends after the answer, the
 * head says `Connection: close`. A head that does not fit its buffer is not
 * written at all. Pure, so `response_head_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_HTTP_RESPONSE_HEAD_HPP_
#define PRVSLY_INTERFACE_ADMIN_HTTP_RESPONSE_HEAD_HPP_

#include "interface/admin-http/request_head.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::http {

/// The status of an answer that turns the connection into a WebSocket (`websocket_handshake.hpp`): `101`. It has no body, and the connection stays open after it.
inline constexpr int kStatusSwitchingProtocols = 101;

/// The status of an answer that worked: `200`.
inline constexpr int kStatusOk = 200;

/// The status of an answer without content, which has no body: `204`. The HTTPS client (`interface/admin-fetch/response_reader.hpp`) reads no body after it.
inline constexpr int kStatusNoContent = 204;

/// The status of a file the browser already holds, answered without the file: `304`.
inline constexpr int kStatusNotModified = 304;

/// The status of a request the server's state forbids, such as setting a password already set: `409`.
inline constexpr int kStatusConflict = 409;

/// The status of a request from a page or a person the server does not serve: `403`.
inline constexpr int kStatusForbidden = 403;

/// The status of a route the server does not have: `404`.
inline constexpr int kStatusNotFound = 404;

/// The status of a request whose body is larger than the server takes: `413`.
inline constexpr int kStatusContentTooLarge = 413;

/// The status of a request addressed to a name that is not this machine's: `421`.
inline constexpr int kStatusMisdirected = 421;

/// The status of a source that asked too often: `429`.
inline constexpr int kStatusTooManyRequests = 429;

/// The status of a failure on the server's side: `500`.
inline constexpr int kStatusServerError = 500;

/// The status of a server that has no room for the request: `503`.
inline constexpr int kStatusUnavailable = 503;

/// What `ReasonPhrase()` returns for a status it does not know: `Unknown`.
inline constexpr std::string_view kReasonUnknown = "Unknown";

/** @brief What goes into the head of an answer. */
struct ResponseHead {
  int status = kStatusOk;                    ///< The status; `kStatusOk` by default.
  std::span<const HeaderField> fields;       ///< The fields written before `Content-Length`, in order; none by default.
  std::uint64_t content_length = 0;          ///< The size of the body, from `0` to `18446744073709551615`; `0` by default.
  bool closing = false;                      ///< Whether the connection ends after the answer, written as `Connection: close`; `false` by default.
  bool with_length = true;                   ///< Whether `Content-Length` is written: `true` by default, `false` for a `304`, which has no body to give a length for, and for an event stream, whose body has no end.
};

/**
 * @brief The reason phrase of a status.
 * @param status Any number.
 * @return The phrase of a status the server answers with, `kReasonUnknown` for any other.
 */
[[nodiscard]] std::string_view ReasonPhrase(int status);

/**
 * @brief Writes the head of an answer.
 * @param head What the head holds.
 * @param out Where it goes.
 * @return The bytes written, up to and with the blank line; `0` if the head
 *         does not fit @p out, with nothing written.
 */
[[nodiscard]] std::size_t WriteResponseHead(const ResponseHead &head, std::span<char> out);

}  // namespace prvsly::http

#endif  // PRVSLY_INTERFACE_ADMIN_HTTP_RESPONSE_HEAD_HPP_
