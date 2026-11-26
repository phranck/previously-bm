/**
 * @file web_address.cpp
 * @brief Whether a text is an https address the admin may fetch: see `web_address.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-fetch/web_address.hpp"

#include "core/numbers/whole_number.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <utility>

namespace prvsly::fetch {

namespace {

/// What stands between the scheme and the host: `"://"`.
constexpr std::string_view kSchemeEnd = "://";

/// The characters that end the host and its port: the path's `/`, the query's `?` and the fragment's `#`.
constexpr std::string_view kAuthorityEnds = "/?#";

/// The character that ends the request target: the fragment's `#`, which a request never carries.
constexpr char kFragmentStart = '#';

/// The character that starts the query: `'?'`.
constexpr char kQueryStart = '?';

/// The target of an address whose path is empty: `"/"`.
constexpr std::string_view kRootPath = "/";

/// What stands between the host and its port: `':'`.
constexpr char kPortSeparator = ':';

/// The most digits of a port: `5`, as `65535` has.
constexpr std::size_t kPortDigitsMax = 5;

/// Between the parts of a host: `'.'`.
constexpr char kHostDot = '.';

/// The first printable ASCII character that is no blank: `'!'`.
constexpr char kFirstVisible = '!';

/// The last printable ASCII character: `'~'`.
constexpr char kLastVisible = '~';

/// What a lowercase letter lies above its capital by in ASCII: `32`.
constexpr char kCaseDistance = 'a' - 'A';

/**
 * @brief Whether a character is an ASCII digit.
 * @param character Any character.
 * @return `true` for `0` to `9`.
 */
bool IsDigit(char character) { return character >= '0' && character <= '9'; }

/**
 * @brief Whether a character is an ASCII letter.
 * @param character Any character.
 * @return `true` for `a` to `z` and `A` to `Z`.
 */
bool IsLetter(char character) { return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z'); }

/**
 * @brief A character in lowercase.
 * @param character Any character.
 * @return The lowercase letter for a capital; the character itself for any other.
 */
char Lowered(char character) { return character >= 'A' && character <= 'Z' ? static_cast<char>(character + kCaseDistance) : character; }

/**
 * @brief A text in lowercase.
 * @param text Any text.
 * @return It with every ASCII capital lowered.
 */
std::string LowerCase(std::string_view text) {
  std::string lowered(text);
  std::ranges::transform(lowered, lowered.begin(), Lowered);
  return lowered;
}

/**
 * @brief Whether a host is one `ReadWebAddress()` takes.
 * @param host The host as written.
 * @return `true` for letters, digits, dots and hyphens with at least one letter or hyphen; `false` for an empty host and one of digits and dots alone.
 */
bool IsHostName(std::string_view host) {
  const bool allowed = std::ranges::all_of(host, [](char character) { return IsLetter(character) || IsDigit(character) || character == kHostDot || character == '-'; });
  const bool numeric = std::ranges::all_of(host, [](char character) { return IsDigit(character) || character == kHostDot; });
  return !host.empty() && allowed && !numeric;
}

/**
 * @brief Reads a port.
 * @param port The port as written, after its `:`.
 * @return The port for one to `kPortDigitsMax` digits from `1` to `65535`; none for anything else.
 */
std::optional<std::uint16_t> ReadPort(std::string_view port) {
  if (port.empty() || port.size() > kPortDigitsMax || !std::ranges::all_of(port, IsDigit)) {
    return std::nullopt;
  }
  const std::optional<unsigned> number = WholeNumber<unsigned>(port);
  if (!number || *number == 0 || *number > std::numeric_limits<std::uint16_t>::max()) {
    return std::nullopt;
  }
  return static_cast<std::uint16_t>(*number);
}

}  // namespace

std::optional<WebAddress> ReadWebAddress(std::string_view text) {
  if (!std::ranges::all_of(text, [](char character) { return character >= kFirstVisible && character <= kLastVisible; })) {
    return std::nullopt;
  }
  const std::size_t scheme_end = text.find(kSchemeEnd);
  if (scheme_end == std::string_view::npos || LowerCase(text.substr(0, scheme_end)) != kWebScheme) {
    return std::nullopt;
  }
  const std::string_view rest = text.substr(scheme_end + kSchemeEnd.size());
  const std::size_t authority_end = std::min(rest.find_first_of(kAuthorityEnds), rest.size());
  std::string_view host = rest.substr(0, authority_end);
  std::uint16_t port = kHttpsPort;
  if (const std::size_t colon = host.find(kPortSeparator); colon != std::string_view::npos) {
    const std::optional<std::uint16_t> read = ReadPort(host.substr(colon + 1));
    if (!read) {
      return std::nullopt;
    }
    port = *read;
    host = host.substr(0, colon);
  }
  if (!IsHostName(host)) {
    return std::nullopt;
  }
  std::string_view after_host = rest.substr(authority_end);
  after_host = after_host.substr(0, std::min(after_host.find(kFragmentStart), after_host.size()));
  const std::string_view path = after_host.substr(0, std::min(after_host.find(kQueryStart), after_host.size()));
  std::string target(path.empty() ? kRootPath : path);
  target.append(after_host.substr(path.size()));
  return WebAddress{.host = LowerCase(host), .port = port, .path = path, .target = std::move(target)};
}

std::string PathSegment(std::string_view text) {
  // The digits a byte is written in, uppercase as `quote()` writes them.
  constexpr std::string_view kDigits = "0123456789ABCDEF";
  // The bits of a byte's high half, which the first digit writes: `4`.
  constexpr unsigned kHalfBits = 4;
  // The bits of its low half, which the second digit writes: `0x0F`.
  constexpr unsigned kLowHalf = 0x0FU;
  // RFC 3986's unreserved characters beside the letters and digits, which stay as they are.
  constexpr std::string_view kUnreservedMarks = "-._~";
  std::string segment;
  segment.reserve(text.size());
  for (const char character : text) {
    if (IsLetter(character) || IsDigit(character) || kUnreservedMarks.find(character) != std::string_view::npos) {
      segment.push_back(character);
      continue;
    }
    const auto byte = static_cast<unsigned char>(character);
    segment.push_back(kPercentMark);
    segment.push_back(kDigits.at(byte >> kHalfBits));
    segment.push_back(kDigits.at(byte & kLowHalf));
  }
  return segment;
}

}  // namespace prvsly::fetch
