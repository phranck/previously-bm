/**
 * @file responder.hpp
 * @brief The Pi's mDNS responder: it answers for name.local with the Pi's
 *        address.
 *
 * Once DHCP has given the network an address, the responder probes for the
 * name, announces it, and then answers every query for it: by multicast,
 * or straight back to a querier on another port than mDNS's (RFC 6762,
 * sections 6, 6.7, 8.1 and 8.3). It announces the name again whenever the
 * address changes (section 8.4). When another host claims the name for
 * itself, the responder takes the name with `"-2"`, `"-3"` and on, up to
 * `"-99"`, and probes again (section 9). A proxy's answer for the name,
 * such as a router's from its DHCP leases, leaves the name as it is
 * (`prvsly::mdns::FindRival()`).
 *
 * The messages are `core/mdns`'s; this is the part on Circle's network.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_NETWORK_RESPONDER_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_NETWORK_RESPONDER_HPP_

class CNetSubSystem;

namespace prvsly {

/**
 * @brief Starts the responder as a task of Circle's scheduler, named
 *        `"mdns"`.
 *
 * Call once, for the one network; `StartNameService()` in `name.cpp` does.
 * The task polls for an address every 100 ms, then listens on UDP port
 * `5353` in the group `224.0.0.251`. Without that socket it logs
 * `"mDNS: no socket on port 5353"` and ends; once every name up to `"-99"`
 * is taken it logs that and ends too.
 *
 * @param network The network; it lives as long as the Pi runs.
 * @param hostname The name to answer to, without `".local"`; a hostname
 *        (`prvsly_hostname_valid()`) that lives as long as the Pi runs.
 */
void StartResponder(CNetSubSystem *network, const char *hostname);

/**
 * @brief The name the responder answers to, without `".local"`.
 * @return It once probing has settled on it: the hostname, or it with
 *         `"-2"` to `"-99"`; `nullptr` before, if the responder couldn't
 *         start, and once it ended. `NetworkName()` then gives the hostname
 *         itself.
 */
const char *ResponderName();

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_NETWORK_RESPONDER_HPP_
