/**
 * @file ethernet_reading.h
 * @brief The NeXT's Ethernet chip as the admin's system state shows it.
 *
 * Previous's `src/ethernet.c` fills it in (`prvsly_ethernet_read()`), which
 * sees it through `prefix.h`, and the emulator's reading of the NeXT's
 * counters holds it (`prvsly::machine::NetworkReading` in
 * `emulator/previous/machine/state.hpp`). This header is C, for Previous's C
 * as much as the emulator's C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_HOST_ETHERNET_READING_H_
#define PRVSLY_EMULATOR_PREVIOUS_HOST_ETHERNET_READING_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief The NeXT's Ethernet chip at one moment (`prvsly_ethernet_read()`).
 *
 * Every field is `0` and `false` in a reading taken before Previous started
 * the chip.
 */
struct prvsly_ethernet_reading {
  /// The transmitter's status register, `0x00` to `0xFF`; `0x80` is ready
  /// (`TXSTAT_READY` in `src/ethernet.c`), `0x40` is the network busy
  /// with a frame being received (`TXSTAT_NET_BUSY`). `0` by default.
  uint8_t transmitter_status;
  /// The transmitter's interrupt mask, `0x00` to `0xFF`; `0` by default.
  uint8_t transmitter_mask;
  /// The transmitter's mode, `0x00` to `0xFF`; on a Turbo `0x80` sends
  /// (`TXMODE_ENABLE`), `0x02` loops back and `0x04` is twisted pair. `0` by
  /// default.
  uint8_t transmitter_mode;
  /// The receiver's status register, `0x00` to `0xFF`; `0x80` is a frame
  /// received (`RXSTAT_PKT_OK`), `0x01` an overflow. `0` by default.
  uint8_t receiver_status;
  /// The receiver's interrupt mask, `0x00` to `0xFF`; `0` by default.
  uint8_t receiver_mask;
  /// The receiver's mode, `0x00` to `0xFF`; on a Turbo `0x80` receives
  /// (`RX_ENABLED`), `0x02` takes frames for the NeXT's own address as well
  /// as broadcasts, and `0x01` every frame. `0` by default.
  uint8_t receiver_mode;
  /// The reset register, `0x00` to `0xFF`; `0x80` holds the chip in reset
  /// (`EN_RESET`). `0` by default.
  uint8_t reset;
  /// How the chip is connected, as it last worked it out: `0` disconnected,
  /// `1` loopback, `2` thin wire, `3` twisted pair (`EN_DISCONNECTED` to
  /// `EN_TWISTEDPAIR`). `0` by default.
  uint8_t connection;
  /// Whether the receiver is copying a frame into the NeXT's memory
  /// (`RECV_STATE_RECEIVING`) rather than waiting for one; `false` by
  /// default.
  bool receiving;
  /// The bytes of the frame in the receive buffer not yet in the NeXT's
  /// memory, `0` to `EN_BUF_MAX`; `0` by default and while it is empty.
  uint32_t receive_buffer_bytes;
  /// The bytes of the frame in the transmit buffer not yet sent, `0` to
  /// `EN_BUF_MAX`; `0` by default and while it is empty.
  uint32_t transmit_buffer_bytes;
};

/**
 * @brief Reads the NeXT's Ethernet chip, on the emulator's thread, which
 *        alone changes it.
 *
 * Previous's `src/ethernet.c` defines it, as the patch
 * `patches/previous/enet_reading.diff` has it, and the emulator reads it each
 * tick (`ReadSpeed()` in `emulator/previous/machine/previous_run.cpp`).
 *
 * @param reading The reading, written whole.
 */
void prvsly_ethernet_read(struct prvsly_ethernet_reading *reading);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_EMULATOR_PREVIOUS_HOST_ETHERNET_READING_H_ */
