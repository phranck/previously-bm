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

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief The frames between the NeXT's Ethernet chip and SLiRP since SLiRP
 *        last started, as the admin's system state shows them
 *        (`prvsly_next_network_read()`).
 *
 * A start that stops on its network shows with it which side stopped: the
 * NeXT, when `frames_from_next` stays still, or the way back, when frames
 * wait in the queue or `frames_to_next` stays still. Every field is `0` and
 * `false` before SLiRP first starts.
 */
struct prvsly_network_reading {
  /// Whether SLiRP runs (`enet_slirp_start()` until `enet_slirp_stop()`);
  /// `false` by default.
  bool started;
  /// The frames the NeXT's Ethernet chip sent SLiRP since it last started,
  /// counting on past `0xFFFFFFFF` from `0`; `0` by default.
  uint32_t frames_from_next;
  /// The frames the chip took from SLiRP's queue since then, likewise,
  /// whether its receiver kept them or refused them; `0` by default.
  uint32_t frames_to_next;
  /// The frames waiting in the queue for the chip, `0` to `128`
  /// (`kQueuedPackets` in `slirp_calls.cpp`); `0` by default.
  uint32_t queued;
  /// The frames for the NeXT dropped since then because the queue was full,
  /// counting on as `frames_from_next` does; `0` by default.
  uint32_t dropped;
};

/**
 * @brief Reads the frames between the NeXT and SLiRP, on the emulator's
 *        thread, which alone changes them.
 *
 * The emulator reads them each tick with the NeXT's Ethernet chip
 * (`ReadSpeed()` in `emulator/previous/machine/previous_run.cpp`).
 *
 * @param reading The reading, written whole.
 */
void prvsly_next_network_read(struct prvsly_network_reading *reading);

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
