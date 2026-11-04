/**
 * @file request_head.cpp
 * @brief The request head parser: see `request_head.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-http/request_head.hpp"

#include "core/memory/span_at.hpp"
#include "core/numbers/whole_number.hpp"
#include "core/text/any_case.hpp"
#include "core/text/trim.hpp"

#include <algorithm>

namespace prvsly::http {

namespace {

constexpr std::string_view kLineEnd = "\r\n";        ///< Ends every line of a head.
constexpr std::string_view kHeadEnd = "\r\n\r\n";    ///< Ends the last header line and the head.
constexpr char kSpace = ' ';                          ///< Between the parts of the request line.
constexpr char kTab = '\t';                           ///< May stand around a header value.
constexpr std::string_view kBlanks = " \t";           ///< What is left out around a header value.
constexpr char kColon = ':';                          ///< Between a header's name and value.
constexpr char kQuery = '?';                          ///< Between a target's path and its query.
constexpr char kLastControl = '\x1f';                 ///< The last of the control characters below the space.
constexpr char kDelete = '\x7f';                      ///< DEL, a control character.
constexpr std::string_view kTokenSymbols = "!#$%&'*+-.^_`|~";  ///< The characters besides letters and digits a header name may hold.
constexpr std::string_view kMethodGet = "GET";        ///< The method `Method::kGet`.
constexpr std::string_view kMethodPost = "POST";      ///< The method `Method::kPost`.
constexpr std::string_view kVersion10 = "HTTP/1.0";   ///< The version `Version::kHttp10`.
constexpr std::string_view kVersion11 = "HTTP/1.1";   ///< The version `Version::kHttp11`.
constexpr std::string_view kVersionPrefix = "HTTP/";  ///< Starts every HTTP version.
constexpr std::size_t kVersionLength = 8;             ///< The characters of a version: `HTTP/1.1`.
constexpr std::string_view kNameHost = "host";                          ///< The header that names the machine asked.
constexpr std::string_view kNameContentLength = "content-length";      ///< The header that gives the body's size.
constexpr std::string_view kNameTransferEncoding = "transfer-encoding";  ///< The header the server refuses.
constexpr std::string_view kNameConnection = "connection";             ///< The header that may ask to close.
constexpr std::string_view kTokenClose = "close";                      ///< The `Connection` token that ends the connection.
constexpr char kTokenSeparator = ',';                                  ///< Between the tokens of a `Connection` header.

/**
 * @brief A refusal.
 * @param status The status the answer carries.
 * @return The result.
 */
constexpr HeadResult Refuse(int status) { return {.state = HeadState::kRefused, .status = status, .length = 0}; }

/**
 * @brief Whether the bytes hold no control character and no line end but CR LF.
 * @param text The head, or the part of it received.
 * @return `false` for a NUL or another control character other than a tab, a
 *         bare CR or a bare LF; a CR at the very end may be followed by its LF
 *         later.
 */
bool WellFormedBytes(std::string_view text) {
  for (std::size_t index = 0; index < text.size(); ++index) {
    const char character = At(std::span<const char>{text}, index);
    if (character == '\n') {
      if (index == 0 || At(std::span<const char>{text}, index - 1) != '\r') {
        return false;
      }
    } else if (character == '\r') {
      if (index + 1 < text.size() && At(std::span<const char>{text}, index + 1) != '\n') {
        return false;
      }
    } else if ((static_cast<unsigned char>(character) <= static_cast<unsigned char>(kLastControl) && character != kTab) ||
               character == kDelete) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Whether a character may be in a header's name.
 * @param character Any character.
 * @return `true` for a letter, a digit and the symbols of `kTokenSymbols`.
 */
bool IsTokenCharacter(char character) {
  const bool letter = (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z');
  const bool digit = character >= '0' && character <= '9';
  return letter || digit || kTokenSymbols.find(character) != std::string_view::npos;
}

/**
 * @brief Whether a `Connection` header lists the token `close`.
 * @param value The header's value.
 * @return `true` if one of its comma-separated tokens is `close`, in any case.
 */
bool ListsClose(std::string_view value) {
  while (!value.empty()) {
    const std::size_t end = value.find(kTokenSeparator);
    if (EqualAnyCase(TrimmedText(value.substr(0, end), kBlanks), kTokenClose)) {
      return true;
    }
    if (end == std::string_view::npos) {
      break;
    }
    value.remove_prefix(end + 1);
  }
  return false;
}

/**
 * @brief Reads the request line into a head.
 * @param line The line without its CR LF.
 * @param head Where the method, version and target go.
 * @return `0` if it is right, or the status of its refusal.
 */
int ReadRequestLine(std::string_view line, RequestHead &head) {
  const std::size_t first_space = line.find(kSpace);
  if (first_space == std::string_view::npos) {
    return kStatusBadRequest;
  }
  const std::string_view method = line.substr(0, first_space);
  const std::string_view rest = line.substr(first_space + 1);
  const std::size_t second_space = rest.find(kSpace);
  if (second_space == std::string_view::npos) {
    return kStatusBadRequest;
  }
  const std::string_view target = rest.substr(0, second_space);
  const std::string_view version = rest.substr(second_space + 1);
  if (target.empty() || target.front() != '/') {
    return kStatusBadRequest;
  }
  if (method == kMethodGet) {
    head.method = Method::kGet;
  } else if (method == kMethodPost) {
    head.method = Method::kPost;
  } else {
    return kStatusNotImplemented;
  }
  if (version == kVersion11) {
    head.version = Version::kHttp11;
  } else if (version == kVersion10) {
    head.version = Version::kHttp10;
  } else if (version.size() == kVersionLength && version.starts_with(kVersionPrefix)) {
    return kStatusVersionNotSupported;
  } else {
    return kStatusBadRequest;
  }
  head.target = target;
  const std::size_t query = target.find(kQuery);
  head.path = target.substr(0, query);
  head.query = query == std::string_view::npos ? std::string_view{} : target.substr(query + 1);
  return 0;
}

/**
 * @brief What the headers read so far add up to.
 */
struct Seen {
  bool host = false;                 ///< Whether a `Host` was there; `false` by default.
  bool close = false;                ///< Whether `Connection` listed `close`; `false` by default.
};

/**
 * @brief Takes the header lines that mean something to the parser.
 * @param field The header line.
 * @param head Where the host and the length go.
 * @param seen What was seen before; updated.
 * @return `0` if the line is right, or the status of its refusal.
 */
int ReadSpecialHeader(const HeaderField &field, RequestHead &head, Seen &seen) {
  if (EqualAnyCase(field.name, kNameHost)) {
    if (seen.host) {
      return kStatusBadRequest;
    }
    seen.host = true;
    head.host = field.value;
  } else if (EqualAnyCase(field.name, kNameContentLength)) {
    const std::optional<std::uint64_t> length =
        field.value.size() <= kContentLengthDigitsMax ? WholeNumber<std::uint64_t>(field.value) : std::nullopt;
    if (!length || (head.content_length && *head.content_length != *length)) {
      return kStatusBadRequest;
    }
    head.content_length = length;
  } else if (EqualAnyCase(field.name, kNameTransferEncoding)) {
    return kStatusNotImplemented;
  } else if (EqualAnyCase(field.name, kNameConnection) && ListsClose(field.value)) {
    seen.close = true;
  }
  return 0;
}

/**
 * @brief Reads the header lines.
 * @param lines The head after its request line, up to and with the blank line.
 * @param head Where the headers go.
 * @return `0` if they are right, or the status of the refusal.
 */
int ReadHeaders(std::string_view lines, RequestHead &head) {
  Seen seen;
  while (lines != kLineEnd) {
    const std::size_t end = lines.find(kLineEnd);
    const std::string_view line = lines.substr(0, end);
    lines.remove_prefix(end + kLineEnd.size());
    const std::size_t colon = line.find(kColon);
    if (colon == std::string_view::npos || colon == 0) {
      return kStatusBadRequest;
    }
    const std::string_view name = line.substr(0, colon);
    if (!std::ranges::all_of(name, IsTokenCharacter)) {
      return kStatusBadRequest;
    }
    if (head.header_count == kHeaderCountMax) {
      return kStatusHeadersTooLarge;
    }
    const HeaderField field{.name = name, .value = TrimmedText(line.substr(colon + 1), kBlanks)};
    At(std::span<HeaderField>{head.headers}, head.header_count++) = field;
    if (const int refused = ReadSpecialHeader(field, head, seen); refused != 0) {
      return refused;
    }
  }
  if (!seen.host) {
    return kStatusBadRequest;
  }
  head.keeps_alive = head.version == Version::kHttp11 && !seen.close;
  return 0;
}

}  // namespace

std::string_view MethodName(Method method) { return method == Method::kPost ? kMethodPost : kMethodGet; }

std::optional<std::string_view> RequestHead::Header(std::string_view name) const {
  for (std::size_t index = 0; index < header_count; ++index) {
    const HeaderField &field = headers.at(index);
    if (EqualAnyCase(field.name, name)) {
      return field.value;
    }
  }
  return std::nullopt;
}

HeadResult ParseRequestHead(std::string_view received, RequestHead &head) {
  head = RequestHead{};
  const std::size_t end = received.find(kHeadEnd);
  const bool whole = end != std::string_view::npos;
  const std::string_view text = whole ? received.substr(0, end + kHeadEnd.size()) : received;
  if (!WellFormedBytes(text)) {
    return Refuse(kStatusBadRequest);
  }
  const std::size_t line_end = text.find(kLineEnd);
  if (std::min(line_end, text.size()) > kRequestLineBytesMax) {
    return Refuse(kStatusUriTooLong);
  }
  if (whole ? text.size() > kHeadBytesMax : text.size() >= kHeadBytesMax) {
    return Refuse(kStatusHeadersTooLarge);
  }
  if (!whole) {
    return {.state = HeadState::kIncomplete, .status = 0, .length = 0};
  }
  if (const int refused = ReadRequestLine(text.substr(0, line_end), head); refused != 0) {
    return Refuse(refused);
  }
  if (const int refused = ReadHeaders(text.substr(line_end + kLineEnd.size()), head); refused != 0) {
    return Refuse(refused);
  }
  return {.state = HeadState::kComplete, .status = 0, .length = text.size()};
}

}  // namespace prvsly::http
