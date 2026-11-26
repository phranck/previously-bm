/**
 * @file archive_hosts.hpp
 * @brief The hosts that are archive.org, which the catalog's covers and lookups, every download from the archive, and the disk systems' fetch may reach.
 *
 * The Python admin's `covers.ARCHIVE_HOSTS` and `downloads` allow
 * `archive.org` and every host below it, such as the `ia800.us.archive.org`
 * a download is redirected to. The rule itself is `HostAllowed()`, so
 * the catalog and the HTTPS client judge a host the same way.
 * `archive_hosts_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FETCH_ARCHIVE_HOSTS_HPP_
#define PRVSLY_INTERFACE_ADMIN_FETCH_ARCHIVE_HOSTS_HPP_

#include "interface/admin-fetch/allowed_hosts.hpp"

#include <array>
#include <string_view>

namespace prvsly::fetch {

/// The archive's hosts: `archive.org` and every host below it.
inline constexpr std::array kArchiveHosts{AllowedHost{.name = "archive.org", .below = true}};

/**
 * @brief Whether a host is archive.org or one below it.
 * @param host A host as `ReadWebAddress()` gives it, in lowercase.
 * @return `true` for `archive.org` and a host that ends in `.archive.org`; `false` for any other and for an empty one.
 */
[[nodiscard]] inline bool IsArchiveHost(std::string_view host) { return HostAllowed(host, kArchiveHosts); }

}  // namespace prvsly::fetch

#endif  // PRVSLY_INTERFACE_ADMIN_FETCH_ARCHIVE_HOSTS_HPP_
