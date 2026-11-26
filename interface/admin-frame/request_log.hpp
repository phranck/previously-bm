/**
 * @file request_log.hpp
 * @brief The one line the admin logs for a request, and the line for an answer that was cut short.
 *
 * The log is a file on the card that anyone holding the card can read, and a
 * request must not be able to write a line of its own into it. So a line holds
 * the source address, the method, the route, the status and the reason, with
 * every byte of the route outside printable ASCII written as `\xhh`, and
 * nothing else: never a query, a body, a `Cookie`, a session or a password.
 * Pure, so `request_log_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_REQUEST_LOG_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_REQUEST_LOG_HPP_

#include "interface/admin-access/source_address.hpp"
#include "interface/admin-http/request_head.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::admin {

/// The most bytes of a route a log line keeps: `128`. A longer route is cut and ends in `...`.
inline constexpr std::size_t kLogRouteBytesMax = 128;

/// The buffer a log line always fits: `640` bytes, which is the longest route written as `\xhh` for every byte, the address, the method, the status and a reason of up to 64 bytes.
inline constexpr std::size_t kLogLineBytesMax = 640;

/// What stands in the line for the route of a request whose head could not be read: `-`.
inline constexpr std::string_view kLogNoRoute = "-";

/** @brief What the log says about one request. */
struct LogEntry {
  SourceAddress source = 0;                    ///< Where the request came from; `0` by default.
  http::Method method = http::Method::kGet;    ///< The method; `kGet` by default.
  std::string_view path;                       ///< The route without its query, as written; `kLogNoRoute` for a head that could not be read; empty by default.
  int status = 0;                              ///< The status of the answer; `0` by default.
  std::string_view reason;                     ///< The reason of a refusal, at most 64 bytes; empty for none and by default.
};

/// The most bytes of the cause in the line for an answer cut short: `64`. A longer cause is cut.
inline constexpr std::size_t kCutCauseBytesMax = 64;

/// The bytes the line for an answer cut short adds to the line of its request: `160`, which holds the words around the two counts, the counts of up to 20 digits each, and a cause of up to `kCutCauseBytesMax` bytes.
inline constexpr std::size_t kCutTailBytesMax = 160;

/// The buffer the line for an answer cut short always fits: `800` bytes, `kLogLineBytesMax` and `kCutTailBytesMax`.
inline constexpr std::size_t kCutLineBytesMax = kLogLineBytesMax + kCutTailBytesMax;

/** @brief What the log says about an answer that ended before all of it was sent. */
struct CutEntry {
  LogEntry answer;          ///< The request and the status of its answer, with no reason; a default entry by default.
  std::uint64_t sent = 0;   ///< The bytes of the answer that were sent, head and body; `0` by default.
  std::uint64_t total = 0;  ///< The bytes the answer has, head and body, as its head promised them; `0` by default.
  std::string_view cause;   ///< Why it ended, at most `kCutCauseBytesMax` bytes; empty by default.
};

/**
 * @brief Whether a request is worth a line.
 * @param path The request's route.
 * @param status The status of the answer.
 * @return `true` for a route under `/api/` and for any answer from `400` up; `false` for a file that was served.
 */
[[nodiscard]] bool ShouldLog(std::string_view path, int status);

/**
 * @brief Writes the line for a request, without a line end.
 * @param entry What happened.
 * @param out Where the line goes, `kLogLineBytesMax` bytes or more.
 * @return The bytes written; `0` if they do not fit @p out.
 */
[[nodiscard]] std::size_t WriteLogLine(const LogEntry &entry, std::span<char> out);

/**
 * @brief Writes the line for an answer cut short, without a line end: the request's line (`WriteLogLine()`), then `cut short after <sent> of <total> bytes: <cause>`.
 * @param entry What happened.
 * @param out Where the line goes, `kCutLineBytesMax` bytes or more.
 * @return The bytes written; `0` if they do not fit @p out.
 *
 * It is written for every route, a file that was served included, since an answer cut short is a failure (`ShouldLog()`).
 */
[[nodiscard]] std::size_t WriteCutLine(const CutEntry &entry, std::span<char> out);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_REQUEST_LOG_HPP_
