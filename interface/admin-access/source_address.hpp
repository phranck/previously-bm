/**
 * @file source_address.hpp
 * @brief The address a request came from, as the admin counts it.
 *
 * Wrong passwords and open event streams are counted for the address a
 * request came from, and by nothing else, since there is one secret here and
 * no accounts to count against.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_ACCESS_SOURCE_ADDRESS_HPP_
#define PRVSLY_INTERFACE_ADMIN_ACCESS_SOURCE_ADDRESS_HPP_

#include <cstdint>

namespace prvsly::admin {

/// An IPv4 address as one number, most significant byte first: `a.b.c.d` is
/// `a << 24 | b << 16 | c << 8 | d`, which is what `ntohl()` makes of an
/// address in network order and what `AppendIpv4()` writes out as dotted
/// decimal. IPv6 sources have no place here. `0` by default.
using SourceAddress = std::uint32_t;

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_ACCESS_SOURCE_ADDRESS_HPP_
