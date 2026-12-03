//
// ethernet_test_stubs.c
//
// The stand-ins ethernet_test links Previous's ethernet.c with: the
// configuration, the I/O space its registers are read and written through,
// the CPU's registers its log lines name the PC from, the interrupt and event
// calls, the Ethernet DMA channels, SLiRP and the statusbar. The transmit
// channel hands the chip one frame of `TEST_FRAME_BYTES` each time the test
// queues one (`prvsly_test_queue_frame()`), and holds nothing otherwise. The
// receive channel takes nothing, as the test sends while no frame comes in.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "configuration.h"
#include "cycInt.h"
#include "dma.h"
#include "enet_slirp.h"
#include "ethernet.h"
#include "ioMem.h"
#include "log.h"
#include "m68000.h"
#include "statusbar.h"
#include "sysReg.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/// The bytes of the I/O space the test gives the chip: `256`, every
/// register's address masked into it by `IoAccessMask`.
#define TEST_IO_BYTES 256
/// The bytes of the frame the transmit channel hands the chip: `342`, a
/// BOOTP request, as NeXTSTEP sends it when it configures its network.
#define TEST_FRAME_BYTES 342
/// The byte every byte of the frame holds: `0xFF`, so it goes to every
/// address, as a BOOTP request does.
#define TEST_FRAME_BYTE 0xFF

/// Previous's settings, which ethernet.c reads for the machine and its network.
CNF_PARAMS ConfigureParams;
/// The CPU's registers, from which ethernet.c's log lines name the PC; all
/// zero, as the test runs no CPU.
struct regstruct regs;
/// Whether the twisted pair port is chosen on a non-Turbo NeXTstation; `0`,
/// as the test's machine is a Turbo, whose transmitter's mode chooses it.
int bmap_tpe_select = 0;

/// The I/O space the chip's registers are read and written through, all zero
/// at the start.
static uae_u8 s_io[TEST_IO_BYTES] = {0};
/// Previous's I/O space, here `s_io`.
uae_u8 *NEXTIo = s_io;
/// The mask that keeps an address within `s_io`: `TEST_IO_BYTES` minus one.
uint32_t IoAccessMask = TEST_IO_BYTES - 1;
/// The address of the register being read or written; `0`, every register's
/// place in `s_io`.
uint32_t IoAccessCurrentAddress = 0;

/// Whether the transmit channel holds a frame for the chip; `false` at the start.
static bool s_frame_queued = false;
/// The chip's transmitter interrupt as `set_interrupt()` last left it:
/// `true` while it is raised, `false` at the start.
static bool s_transmit_interrupt = false;

/** @brief Puts one frame on the transmit channel, which the chip takes at its next check. */
void prvsly_test_queue_frame(void) {
  s_frame_queued = true;
}

/**
 * @brief Whether the chip's transmitter interrupt is raised.
 * @return `true` while it is, as `set_interrupt()` last left `INT_EN_TX`.
 */
bool prvsly_test_transmit_interrupt(void) {
  return s_transmit_interrupt;
}

/**
 * @brief Writes a byte to one of the chip's registers, as the NeXT's store does.
 * @param write The register's write function, such as `EN_TX_Mode_Write`.
 * @param value The byte.
 */
void prvsly_test_write_register(void (*write)(void), uint8_t value) {
  IoMem_WriteByte(IoAccessCurrentAddress, value);
  write();
}

/**
 * @brief Moves the frame on the transmit channel into the chip's transmit buffer, if one is there.
 * @return `true` where a frame was moved, as the channel then reaches its end.
 */
bool dma_enet_read_memory(void) {
  if (!s_frame_queued) {
    return false;
  }
  memset(enet_tx_buffer.data, TEST_FRAME_BYTE, TEST_FRAME_BYTES);
  enet_tx_buffer.size = TEST_FRAME_BYTES;
  s_frame_queued = false;
  return true;
}

/**
 * @brief Takes nothing, as the test receives no frame.
 * @param eop Whether the frame ends with this transfer, unused.
 */
void dma_enet_write_memory(bool eop) {
  (void)eop;
}

/**
 * @brief Keeps the state of the chip's transmitter interrupt; every other interrupt is ignored.
 * @param intr The interrupt's bit, such as `INT_EN_TX`.
 * @param state `SET_INT` to raise it, `RELEASE_INT` to clear it.
 */
void set_interrupt(uint32_t intr, uint8_t state) {
  if (intr == INT_EN_TX) {
    s_transmit_interrupt = state == SET_INT;
  }
}

/**
 * @brief Does nothing, as the test calls `Ethernet_IO_Handler()` itself for each check.
 * @param RealTime The wait in microseconds, unused.
 * @param FastTime The wait in fast mode, unused.
 * @param i The event, unused.
 */
void CycInt_AddTimeEvent(uint64_t RealTime, uint64_t FastTime, event_id i) {
  (void)RealTime;
  (void)FastTime;
  (void)i;
}

/**
 * @brief Does nothing, as the test calls `Ethernet_IO_Handler()` itself for each check.
 * @param RealTime The wait in microseconds, unused.
 * @param FastTime The wait in fast mode, unused.
 * @param i The event, unused.
 */
void CycInt_UpdateTimeEvent(uint64_t RealTime, uint64_t FastTime, event_id i) {
  (void)RealTime;
  (void)FastTime;
  (void)i;
}

/**
 * @brief Does nothing, as no event is pending.
 * @param i The event, unused.
 */
void CycInt_RemovePendingEvent(event_id i) {
  (void)i;
}

/**
 * @brief Reports every event as pending, so the chip's start adds none.
 * @param i The event, unused.
 * @return `true`.
 */
bool CycInt_EventPending(event_id i) {
  (void)i;
  return true;
}

/** @brief Does nothing, as the test has no network outside. */
void enet_slirp_queue_poll(void) {}

/**
 * @brief Drops the frame, as the test has no network outside.
 * @param pkt The frame, unused.
 * @param pkt_len Its length, unused.
 */
void enet_slirp_input(uint8_t *pkt, int pkt_len) {
  (void)pkt;
  (void)pkt_len;
}

/** @brief Does nothing, as the test has no network outside. */
void enet_slirp_stop(void) {}

/**
 * @brief Does nothing, as the test has no network outside.
 * @param mac The chip's address, unused.
 */
void enet_slirp_start(uint8_t *mac) {
  (void)mac;
}

/** @brief Does nothing, as the test has no network outside. */
void enet_slirp_uninit(void) {}

/**
 * @brief Does nothing, as the test's chip reads no register that faults.
 * @param addr The address, unused.
 * @param ReadWrite Whether it was a read, unused.
 * @param Size The access's size, unused.
 * @param AccessType The kind of access, unused.
 * @param val The value written, unused.
 */
void M68000_BusError(uint32_t addr, int ReadWrite, int Size, int AccessType, uae_u32 val) {
  (void)addr;
  (void)ReadWrite;
  (void)Size;
  (void)AccessType;
  (void)val;
}

/**
 * @brief Does nothing, as the test has no status bar.
 * @param drive The drive whose LED would blink, unused.
 */
void Statusbar_BlinkLed(drive_index_t drive) {
  (void)drive;
}

/**
 * @brief Drops the log line, as the test reads no log.
 * @param nType The line's level, unused.
 * @param psFormat Its format, unused.
 */
void Log_PrintfInt(LOGTYPE nType, const char *psFormat, ...) {
  (void)nType;
  (void)psFormat;
}
