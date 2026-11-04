/**
 * @file request_log.cpp
 * @brief The line logged for a request: see `request_log.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-frame/request_log.hpp"

#include "core/network/ip_text.hpp"
#include "core/text/hex_text.hpp"
#include "core/text/span_writer.hpp"

#include <array>
#include <cstdint>

namespace prvsly::admin {

namespace {

constexpr std::string_view kApiPrefix = "/api/";   ///< The routes that are logged even when they worked.
constexpr int kFirstErrorStatus = 400;             ///< The first status that is logged for every route.
constexpr char kFirstPrintable = '\x21';           ///< The first byte a route is written with as it is: `!`.
constexpr char kLastPrintable = '\x7e';            ///< The last byte a route is written with as it is: `~`.
constexpr char kEscapeStart = '\\';                ///< Starts a byte written as `\xhh`, and is itself written that way.
constexpr std::string_view kEscapeHex = "\\x";     ///< Starts the hexadecimal form of a byte.
constexpr std::string_view kCut = "...";           ///< Ends a route that was cut.
constexpr std::string_view kSeparator = " ";       ///< Between the parts of a line.

/**
 * @brief Whether a byte is written as it is.
 * @param byte Any byte of a route.
 * @return `true` for printable ASCII without blank and without the backslash.
 */
bool IsWrittenAsIs(char byte) { return byte >= kFirstPrintable && byte <= kLastPrintable && byte != kEscapeStart; }

/**
 * @brief Writes a route, escaping what could write a line of its own.
 * @param route The route as written in the request.
 * @param out Where it goes.
 */
void AppendRoute(std::string_view route, SpanWriter &out) {
  const std::string_view kept = route.substr(0, kLogRouteBytesMax);
  for (const char byte : kept) {
    if (IsWrittenAsIs(byte)) {
      out.Append(std::string_view(&byte, 1));
      continue;
    }
    std::array<char, kHexDigitsPerByte> digits{};
    const std::array<std::uint8_t, 1> raw{static_cast<std::uint8_t>(byte)};
    out.Append(kEscapeHex);
    if (WriteHex(raw, digits)) {
      out.Append(std::string_view(digits.data(), digits.size()));
    } else {
      out.Fail();
    }
  }
  if (route.size() > kLogRouteBytesMax) {
    out.Append(kCut);
  }
}

}  // namespace

bool ShouldLog(std::string_view path, int status) { return path.starts_with(kApiPrefix) || status >= kFirstErrorStatus; }

std::size_t WriteLogLine(const LogEntry &entry, std::span<char> out) {
  SpanWriter line(out);
  AppendIpv4(line, entry.source);
  line.Append(kSeparator);
  line.Append(http::MethodName(entry.method));
  line.Append(kSeparator);
  AppendRoute(entry.path, line);
  line.Append(kSeparator);
  line.AppendSigned(entry.status);
  if (!entry.reason.empty()) {
    line.Append(kSeparator);
    line.Append(entry.reason);
  }
  return line.Failed() ? 0 : line.Written().size();
}

}  // namespace prvsly::admin
