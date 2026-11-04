/**
 * @file next_network.h
 * @brief The NeXT's network, kept going on the emulator's thread.
 *
 * SLiRP (Previous's `src/slirp/`) is a NAT router inside the emulator: it
 * answers the NeXT's packets as a network would (BOOTP gives the NeXT
 * 10.0.2.15, and the router's and the DNS server's addresses), and turns
 * its connections into the machine's own. Previous runs it on a thread of
 * its own; here the front end polls it 200 times a second
 * (`slirp_calls.cpp`), with Previous's own NFS, NetInfo, bootparam and
 * other servers (`server_sockets.cpp`), which NeXTSTEP asks for its name
 * and settings as it starts, and which share a folder with it.
 *
 * This header is C, for the emulator's C as much as its C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_NETWORK_NEXT_NETWORK_H_
#define PRVSLY_EMULATOR_PREVIOUS_NETWORK_NEXT_NETWORK_H_

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief SLiRP's connections and timers, and Previous's servers' requests,
 *        without waiting.
 *
 * The front end calls it on each of its ticks, 200 a second of the NeXT's
 * time (`Tick` in `emulator/previous/machine/front_end.cpp`), and the time
 * it takes counts as `PRVSLY_PROFILE_NETWORK`. It does nothing until the
 * NeXT's Ethernet has started SLiRP. Each call takes the DNS server the
 * machine's network was given, if SLiRP has none yet, and every 30 s of the
 * NeXT's time sends the NeXT SLiRP's routing table.
 */
void prvsly_next_network_poll(void);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_EMULATOR_PREVIOUS_NETWORK_NEXT_NETWORK_H_ */
