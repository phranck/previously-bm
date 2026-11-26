/**
 * @file response_head.cpp
 * @brief The head of an answer: see `response_head.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-http/response_head.hpp"

#include "core/text/span_writer.hpp"

#include <algorithm>
#include <array>

namespace prvsly::http {

namespace {

/** @brief One status and its reason. */
struct Reason {
  int status = 0;             ///< The status; `0` by default.
  std::string_view phrase;    ///< Its reason phrase; empty by default.
};

/// Every status the server answers with, and its phrase.
constexpr std::array<Reason, 16> kReasons{{{.status = kStatusSwitchingProtocols, .phrase = "Switching Protocols"},
                                           {.status = kStatusOk, .phrase = "OK"},
                                           {.status = kStatusNotModified, .phrase = "Not Modified"},
                                           {.status = kStatusBadRequest, .phrase = "Bad Request"},
                                           {.status = kStatusForbidden, .phrase = "Forbidden"},
                                           {.status = kStatusNotFound, .phrase = "Not Found"},
                                           {.status = kStatusConflict, .phrase = "Conflict"},
                                           {.status = kStatusContentTooLarge, .phrase = "Content Too Large"},
                                           {.status = kStatusUriTooLong, .phrase = "URI Too Long"},
                                           {.status = kStatusMisdirected, .phrase = "Misdirected Request"},
                                           {.status = kStatusTooManyRequests, .phrase = "Too Many Requests"},
                                           {.status = kStatusHeadersTooLarge, .phrase = "Request Header Fields Too Large"},
                                           {.status = kStatusServerError, .phrase = "Internal Server Error"},
                                           {.status = kStatusNotImplemented, .phrase = "Not Implemented"},
                                           {.status = kStatusUnavailable, .phrase = "Service Unavailable"},
                                           {.status = kStatusVersionNotSupported, .phrase = "HTTP Version Not Supported"}}};

constexpr std::string_view kStatusLineStart = "HTTP/1.1 ";   ///< Starts every answer.
constexpr std::string_view kLineEnd = "\r\n";                 ///< Ends every line.
constexpr std::string_view kFieldSeparator = ": ";            ///< Between a field's name and value.
constexpr std::string_view kContentLength = "Content-Length: ";  ///< The field that gives the body's size.
constexpr std::string_view kConnectionClose = "Connection: close\r\n";  ///< The field that ends the connection after the answer.

}  // namespace

std::string_view ReasonPhrase(int status) {
  const auto found = std::ranges::find(kReasons, status, &Reason::status);
  return found == kReasons.end() ? kReasonUnknown : found->phrase;
}

std::size_t WriteResponseHead(const ResponseHead &head, std::span<char> out) {
  SpanWriter writer(out);
  writer.Append(kStatusLineStart);
  writer.AppendSigned(head.status);
  writer.Append(" ");
  writer.Append(ReasonPhrase(head.status));
  writer.Append(kLineEnd);
  for (const HeaderField &field : head.fields) {
    writer.Append(field.name);
    writer.Append(kFieldSeparator);
    writer.Append(field.value);
    writer.Append(kLineEnd);
  }
  if (head.with_length) {
    writer.Append(kContentLength);
    writer.AppendUnsigned(head.content_length);
    writer.Append(kLineEnd);
  }
  if (head.closing) {
    writer.Append(kConnectionClose);
  }
  writer.Append(kLineEnd);
  return writer.Failed() ? 0 : writer.Written().size();
}

}  // namespace prvsly::http
