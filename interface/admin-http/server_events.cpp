/**
 * @file server_events.cpp
 * @brief The bytes of an event stream: see `server_events.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-http/server_events.hpp"

#include "core/text/span_writer.hpp"

namespace prvsly::http {

namespace {

constexpr std::string_view kRetryPrefix = "retry: ";     ///< Starts the line that sets the reconnect time.
constexpr std::string_view kEventPrefix = "event: ";     ///< Starts the line that names an event's kind.
constexpr std::string_view kDataPrefix = "data: ";       ///< Starts the line that holds an event's data.
constexpr std::string_view kLineEnd = "\n";              ///< Ends each line of a stream.
constexpr std::string_view kLineEnds = "\r\n";           ///< The characters that would end a line inside an event's kind or data.

/**
 * @brief Writes a line: its prefix, its text and its end.
 * @param writer Where the line goes.
 * @param prefix What starts the line.
 * @param text What follows the prefix.
 */
void AppendLine(SpanWriter &writer, std::string_view prefix, std::string_view text) {  // NOLINT(bugprone-easily-swappable-parameters): what starts the line and what follows it
  writer.Append(prefix);
  writer.Append(text);
  writer.Append(kLineEnd);
}

}  // namespace

std::size_t WriteEventRetry(std::uint32_t milliseconds, std::span<char> out) {
  SpanWriter writer(out);
  writer.Append(kRetryPrefix);
  writer.AppendUnsigned(milliseconds);
  writer.Append(kLineEnd);
  writer.Append(kLineEnd);
  return writer.Failed() ? 0 : writer.Written().size();
}

std::size_t WriteEvent(std::string_view kind, std::string_view data, std::span<char> out) {
  if (kind.find_first_of(kLineEnds) != std::string_view::npos || data.find_first_of(kLineEnds) != std::string_view::npos) {
    return 0;
  }
  SpanWriter writer(out);
  AppendLine(writer, kEventPrefix, kind);
  AppendLine(writer, kDataPrefix, data);
  writer.Append(kLineEnd);
  return writer.Failed() ? 0 : writer.Written().size();
}

}  // namespace prvsly::http
