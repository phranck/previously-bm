/**
 * @file origin.hpp
 * @brief Which requests the admin serves: those addressed to this machine, and those posted from its own page.
 *
 * DNS rebinding points a page's own domain at this machine's address, and the
 * browser goes on sending that domain in `Host`. Naming a name that is none of
 * this machine's own is refused for that reason. A cookie rides along with every
 * request a browser makes to this machine, including one a page somewhere else
 * caused, so every POST must also say it comes from this machine's page.
 * Pure, so `origin_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_ORIGIN_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_ORIGIN_HPP_

#include <string_view>

namespace prvsly::admin {

/// The request header, in lower case, that says which page a request comes from: `origin`.
inline constexpr std::string_view kHeaderOrigin = "origin";

/**
 * @brief Whether a `Host` header names this machine rather than some other name.
 * @param host The header's value: a name or an address, with a port after it
 *        or not, such as `next5.local:8810` or `[::1]:8810`. Any case.
 * @param hostname This machine's hostname, which its owner may change, so the
 *        caller reads it each time; empty if it has none. It may carry the
 *        domain the network gave it, such as `next5.fritz.box`.
 * @return `true` for an IPv4 or an IPv6 address (the latter in brackets),
 *         `localhost`, @p hostname, @p hostname up to its first dot, and that
 *         short name under `.local`; `false` for any other name, for a port
 *         that is empty or has anything but one to five digits, and for a
 *         @p host that is not a name or an address at all.
 */
[[nodiscard]] bool NamesThisMachine(std::string_view host, std::string_view hostname);

/**
 * @brief Whether an `Origin` header says the request was posted from this machine's own page.
 * @param origin The header's value; empty if the request has none.
 * @param host The request's `Host` header.
 * @return `true` if @p origin is `http://` and @p host, in any case; `false`
 *         for no origin, for `null`, for another scheme or another host.
 */
[[nodiscard]] bool FromThisPage(std::string_view origin, std::string_view host);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_ORIGIN_HPP_
