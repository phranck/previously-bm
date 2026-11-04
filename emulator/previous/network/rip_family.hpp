/**
 * @file rip_family.hpp
 * @brief The address family in the routing tables SLiRP sends the NeXT.
 *
 * SLiRP's routing table broadcasts (Previous's `src/slirp/rip.c`) give each
 * route's address family as the C library's `AF_INET`, which RIP takes to
 * be BSD's, `2`. Circle's C library has `1` (its `sys/socket.h`), which the
 * NeXT's `routed` doesn't know, so it never learned its default route
 * (10.0.2.2) on the Pi. So a RIP packet to the NeXT gets `2`, and its UDP
 * checksum again. The desktop simulator's C library has `2`, and its
 * packets stay as they are. Pure, so `network_test.cpp` tests it on the
 * host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_NETWORK_RIP_FAMILY_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_NETWORK_RIP_FAMILY_HPP_

#include <cstdint>
#include <span>

namespace prvsly {

/// RIP's address family for IP: `2`, BSD's `AF_INET` (RFC 2453, 3.6).
/// `FixRipFamily()` writes it into each route that has the C library's
/// family, and changes nothing where the C library has it already.
inline constexpr unsigned kRipFamilyInet = 2;

/**
 * @brief Gives the routes in a RIP packet to the NeXT RIP's family for IP.
 *
 * Every frame SLiRP sends the NeXT passes through it (`slirp_output` in
 * `slirp_calls.cpp`).
 *
 * @param frame An Ethernet frame for the NeXT; only an IPv4 UDP packet from
 *        port `520` is changed, and its checksum with it unless it has none.
 *        A frame too short or with a length that doesn't fit is left alone.
 * @param library_family The C library's `AF_INET`, which SLiRP wrote: `1`
 *        on the Pi, `2` in the desktop simulator; nothing changes where it
 *        is `kRipFamilyInet` already.
 */
void FixRipFamily(std::span<std::uint8_t> frame, unsigned library_family);

/**
 * @brief The ones' complement sum of a UDP packet's checksum, over IP's
 *        pseudo header.
 *
 * `FixRipFamily()` computes the new checksum by it, and `network_test.cpp`
 * checks a packet with it.
 *
 * @param packet The IP packet, its header and the UDP packet after it.
 * @return The sum, folded to 16 bits, `0` to `0xFFFF`: `0xFFFF` where the
 *         checksum is right. With the checksum field `0` it is the sum of
 *         everything else, whose complement is the checksum.
 */
[[nodiscard]] std::uint32_t UdpChecksumSum(std::span<const std::uint8_t> packet);

}  // namespace prvsly

#endif  // PRVSLY_EMULATOR_PREVIOUS_NETWORK_RIP_FAMILY_HPP_
