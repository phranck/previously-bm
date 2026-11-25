/**
 * @file web_address.cpp
 * @brief Whether a text is an address the admin may download from: see `web_address.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-software/web_address.hpp"

#include <algorithm>
#include <cstddef>

namespace prvsly::admin {

namespace {

/// What stands between the scheme and the host: `"://"`.
constexpr std::string_view kSchemeEnd = "://";

/// The characters that end the host and its port: the path's `/`, the query's `?` and the fragment's `#`.
constexpr std::string_view kAuthorityEnds = "/?#";

/// The characters that end the path: the query's `?` and the fragment's `#`.
constexpr std::string_view kPathEnds = "?#";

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
 * @brief Whether a port is one `ReadWebAddress()` takes.
 * @param port The port as written, after its `:`.
 * @return `true` for one to `kPortDigitsMax` digits.
 */
bool IsPort(std::string_view port) { return !port.empty() && port.size() <= kPortDigitsMax && std::ranges::all_of(port, IsDigit); }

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
  if (const std::size_t colon = host.find(kPortSeparator); colon != std::string_view::npos) {
    if (!IsPort(host.substr(colon + 1))) {
      return std::nullopt;
    }
    host = host.substr(0, colon);
  }
  if (!IsHostName(host)) {
    return std::nullopt;
  }
  std::string_view path = rest.substr(authority_end);
  path = path.substr(0, std::min(path.find_first_of(kPathEnds), path.size()));
  return WebAddress{.host = LowerCase(host), .path = path};
}

bool IsArchiveHost(std::string_view host) {
  if (host == kArchiveHost) {
    return true;
  }
  return host.size() > kArchiveHost.size() && host.ends_with(kArchiveHost) && host.at(host.size() - kArchiveHost.size() - 1) == kHostDot;
}

}  // namespace prvsly::admin
