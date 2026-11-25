/**
 * @file web_address.hpp
 * @brief Whether a text is an address the admin may download from, its host, and whether that host is archive.org.
 *
 * The software catalog names where each entry is downloaded from and where
 * its cover is. The Python admin takes an address that Python's
 * `urllib.parse.urlsplit()` reads as `https` with a host, no user and no
 * password, whose host is no IP address (`software._is_address()`). This
 * reads the same with stricter rules, so a text that would read differently
 * elsewhere is refused rather than read one way here: the address is
 * printable ASCII without blanks, the host only letters, digits, dots and
 * hyphens, a port only digits. Pure, so `web_address_test.cpp` tests it on
 * the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_SOFTWARE_WEB_ADDRESS_HPP_
#define PRVSLY_INTERFACE_ADMIN_SOFTWARE_WEB_ADDRESS_HPP_

#include <optional>
#include <string>
#include <string_view>

namespace prvsly::admin {

/// The one scheme an address may have: `"https"`, compared in any case, as `urlsplit()` lowers it.
inline constexpr std::string_view kWebScheme = "https";

/// The host of archive.org: `"archive.org"`. An address on it or on a host below it, such as `ia800.us.archive.org`, is on the archive, as the Python admin's `ARCHIVE_HOSTS`.
inline constexpr std::string_view kArchiveHost = "archive.org";

/** @brief The parts of an address the catalog reads. */
struct WebAddress {
  std::string host{};        ///< The host, in lowercase, as `urlsplit().hostname` gives it; empty by default.
  std::string_view path{};   ///< The path, from its first `/` up to a `?` or `#`, empty where the address has none; a view of the text read. Empty by default.
};

/**
 * @brief Reads an address the admin may download from.
 * @param text Any text.
 * @return Its host and path where it is `https://`, then a host of letters, digits, dots and hyphens that is neither empty nor only digits and dots (which `ipaddress` reads as an IP address), and an optional `:` with one to five digits, then nothing or a path, query or fragment, all printable ASCII without a blank; none for anything else, a user or password, a bracketed host, and a text with a blank or a byte outside printable ASCII too.
 */
[[nodiscard]] std::optional<WebAddress> ReadWebAddress(std::string_view text);

/**
 * @brief Whether a host is archive.org or a host below it.
 * @param host A host as `ReadWebAddress()` gives it, in lowercase.
 * @return `true` for `kArchiveHost` and for any host that ends in `.` and it; `false` for any other, `archive.org.example.com` too.
 */
[[nodiscard]] bool IsArchiveHost(std::string_view host);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_SOFTWARE_WEB_ADDRESS_HPP_
