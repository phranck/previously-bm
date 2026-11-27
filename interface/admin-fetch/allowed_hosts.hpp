/**
 * @file allowed_hosts.hpp
 * @brief Which hosts a fetch may reach, and which IPv4 addresses lie on the public internet.
 *
 * Every fetch names the hosts it may reach, and the HTTPS client
 * (`fetch.hpp`) checks the first address and each redirect against them,
 * as the Python admin's `fetching.allowed()` does: on the host as read,
 * never on the text, so `archive.org.example.com` is not `archive.org`.
 * The client then connects only to an address on the public internet, so a
 * name that resolves into the Pi's own network or onto itself is refused.
 * Pure, so `allowed_hosts_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FETCH_ALLOWED_HOSTS_HPP_
#define PRVSLY_INTERFACE_ADMIN_FETCH_ALLOWED_HOSTS_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::fetch {

/** @brief One host a fetch may reach. */
struct AllowedHost {
  std::string_view name{};  ///< The host, in lowercase, such as `"archive.org"`; empty by default, which allows nothing.
  /// Whether the hosts below it count too: `true` lets `"archive.org"` allow `"ia800.us.archive.org"`; `false`, the default, allows the host alone.
  bool below = false;
};

/**
 * @brief Whether a host is one of those a fetch may reach.
 * @param host A host as `ReadWebAddress()` gives it, in lowercase.
 * @param hosts The hosts allowed; none allows nothing.
 * @return `true` where @p host is one of @p hosts' names, or ends in `.` and the name of one whose `below` is set; `false` for any other host and for an empty one.
 */
[[nodiscard]] bool HostAllowed(std::string_view host, std::span<const AllowedHost> hosts);

/// The bytes of an IPv4 address: `4`.
inline constexpr std::size_t kIpv4Bytes = 4;

/// An IPv4 address, its most significant byte first, as `"93.184.215.14"` is `{93, 184, 215, 14}`.
using Ipv4Address = std::array<std::uint8_t, kIpv4Bytes>;

/**
 * @brief Whether an IPv4 address lies on the public internet.
 * @param address Any address.
 * @return `false` for the ranges RFC 6890 sets aside, which are this network `0/8`, the private `10/8`, `172.16/12` and `192.168/16`, the shared `100.64/10`, the loopback `127/8`, the link-local `169.254/16`, the protocol assignments `192.0.0/24`, the documentation `192.0.2/24`, `198.51.100/24` and `203.0.113/24`, the benchmarks `198.18/15`, multicast `224/4` and the reserved `240/4` with the broadcast `255.255.255.255`; `true` for every other.
 */
[[nodiscard]] bool IsPublicAddress(const Ipv4Address &address);

}  // namespace prvsly::fetch

#endif  // PRVSLY_INTERFACE_ADMIN_FETCH_ALLOWED_HOSTS_HPP_
