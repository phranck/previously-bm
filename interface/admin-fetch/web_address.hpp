/**
 * @file web_address.hpp
 * @brief Whether a text is an https address the admin may fetch, and its host, port, path and request target.
 *
 * The software catalog names where each entry is downloaded from and where
 * its cover is, and the HTTPS client (`fetch.hpp`) asks those addresses and
 * the redirects it is handed. The Python admin takes an address that
 * Python's `urllib.parse.urlsplit()` reads as `https` with a host, no user
 * and no password, whose host is no IP address (`software._is_address()`).
 * This reads the same with stricter rules, so a text that would read
 * differently elsewhere is refused rather than read one way here: the
 * address is printable ASCII without blanks, the host only letters, digits,
 * dots and hyphens, a port only digits from `1` to `65535`. Pure, so
 * `web_address_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FETCH_WEB_ADDRESS_HPP_
#define PRVSLY_INTERFACE_ADMIN_FETCH_WEB_ADDRESS_HPP_

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace prvsly::fetch {

/// The one scheme an address may have: `"https"`, compared in any case, as `urlsplit()` lowers it.
inline constexpr std::string_view kWebScheme = "https";

/// The port of an address that names none: `443`, HTTPS's own.
inline constexpr std::uint16_t kHttpsPort = 443;

/** @brief The parts of an address the catalog and the HTTPS client read. */
struct WebAddress {
  std::string host{};            ///< The host, in lowercase, as `urlsplit().hostname` gives it; empty by default.
  std::uint16_t port = kHttpsPort;  ///< The port, from `1` to `65535`; `kHttpsPort` where the address names none, and by default.
  std::string_view path{};       ///< The path, from its first `/` up to a `?` or `#`, empty where the address has none; a view of the text read. Empty by default.
  std::string target{};          ///< What a request asks for: the path, `/` where it is empty, and the query with its `?`, without the fragment; empty by default.
};

/**
 * @brief Reads an address the admin may fetch.
 * @param text Any text.
 * @return Its parts where it is `https://`, then a host of letters, digits, dots and hyphens that is neither empty nor only digits and dots (which `ipaddress` reads as an IP address), and an optional `:` with a port from `1` to `65535` in one to five digits, then nothing or a path, query or fragment, all printable ASCII without a blank; none for anything else, a user or password, a bracketed host, and a text with a blank or a byte outside printable ASCII too.
 */
[[nodiscard]] std::optional<WebAddress> ReadWebAddress(std::string_view text);

/// What starts a byte written as two hexadecimal digits in an address: `'%'`.
inline constexpr char kPercentMark = '%';

/**
 * @brief A text as one segment of an address's path, as Python's `urllib.parse.quote()` writes a name without a `/`.
 *
 * The disk systems' archives are named with blanks, such as `Nextstep 3.3 HD
 * Image With Previous.7z`, which an address may not hold (`ReadWebAddress()`).
 *
 * @param text Any text.
 * @return It with every byte but RFC 3986's unreserved ones (letters, digits, `-`, `.`, `_` and `~`) written as `kPercentMark` and two uppercase hexadecimal digits, so a blank is `%20` and a `/` is `%2F`.
 */
[[nodiscard]] std::string PathSegment(std::string_view text);

}  // namespace prvsly::fetch

#endif  // PRVSLY_INTERFACE_ADMIN_FETCH_WEB_ADDRESS_HPP_
