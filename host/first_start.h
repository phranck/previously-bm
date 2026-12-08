/**
 * @file first_start.h
 * @brief The first start of a card Raspberry Pi Imager wrote, as the
 *        emulator's front end shows it: how far the fetch of the card's
 *        system is, the network it waits for, and a request to try again.
 *
 * A card the Imager wrote names a system, which the admin fetches onto the
 * card once the network has an address (`admin::FirstStart` in
 * `interface/admin-disks/first_start.hpp`). Until its disk is on the card the
 * front end shows how far it is in place of the NeXT
 * (`prvsly_front_first_start()` in `emulator/previous/machine/front_calls.h`),
 * and the NeXT then starts from that disk. The Pi answers from what its admin
 * put (`boards/raspberry-pi/admin/shown_first_start.hpp`). The desktop
 * simulator has no first start, so there `prvsly_first_start_read()` always
 * answers `0`.
 *
 * This header is C, as the rest of `host/` is.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_HOST_FIRST_START_H_
#define PRVSLY_HOST_FIRST_START_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief How far a first start is. */
enum prvsly_first_start_phase {
  PRVSLY_FIRST_START_NONE = 0,       /**< The card names no system, or the first start is over. */
  PRVSLY_FIRST_START_NETWORK = 1,    /**< The network has no address yet. */
  PRVSLY_FIRST_START_FETCHING = 2,   /**< The system's archive arrives. */
  PRVSLY_FIRST_START_UNPACKING = 3,  /**< Its disk is unpacked onto the card. */
  PRVSLY_FIRST_START_DONE = 4,       /**< Its disk is on the card. */
  PRVSLY_FIRST_START_FAILED = 5      /**< The fetch failed, and waits to be tried again. */
};

/** @brief A first start as it stands. C has no defaults: `prvsly_first_start_read()` fills in every field. */
struct prvsly_first_start {
  /** How far it is. */
  enum prvsly_first_start_phase phase;
  /** The system's name, as `"NeXTSTEP 3.3"`; never `NULL`, and valid for good. */
  const char *system;
  /** Its disk on the card, from the card's root, as `"/disks/nextstep-3.3.dd"`; never `NULL`, and valid for good. */
  const char *disk;
  /** How far the fetching or the unpacking is, in bytes. */
  uint64_t done;
  /** What that comes to in all, in bytes; `0` while it is not known. */
  uint64_t of;
  /** Why the fetch failed, as its record names it, as `"setup.cannot-fetch"`, `reason_bytes` long and not ended by a NUL; valid for good. */
  const char *reason;
  /** The bytes of `reason`; `0` where the fetch has not failed. */
  unsigned reason_bytes;
  /** `1` where the first start joins the Wi-Fi network the card names; `0` where it uses Ethernet. */
  int wifi;
  /** The name of that Wi-Fi network, as raw bytes, `""` with Ethernet; never `NULL`, and valid for good. */
  const char *wifi_name;
  /** `1` while an Ethernet cable is plugged in, as the network's device last said; `0` otherwise and with Wi-Fi. */
  int cable;
};

/**
 * @brief Reads how the first start stands.
 * @param out Where it goes; `NULL` reads nothing.
 * @return `1` for a card that names a system, @p out filled in; `0` for one
 *         that names none, without an admin, and always in the desktop
 *         simulator, and then @p out is left as it is.
 */
int prvsly_first_start_read(struct prvsly_first_start *out);

/** @brief Asks the admin to try a failed fetch again; nothing in the desktop simulator. */
void prvsly_first_start_retry(void);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_HOST_FIRST_START_H_ */
