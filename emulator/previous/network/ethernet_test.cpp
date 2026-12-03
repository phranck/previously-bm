//
// ethernet_test.cpp
//
// Tests when a Turbo's Ethernet chip (third_party/previous/src/ethernet.c,
// with the patches in patches/previous/ applied) reports a frame it sent.
// With no network on its port it reports 16 collisions and ready together
// at its 16th check, one attempt at each, and nothing before
// (patches/previous/enet_tx_attempts.diff). A transmitter switched off
// before then makes no more attempts and reports nothing. In thin wire, which
// the test's network is, it reports ready at the check that sends the frame.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "emulator/previous/host/ethernet_reading.h"

#include <cstdint>

extern "C" {
#include <configuration.h>
#include <ethernet.h>

void prvsly_test_queue_frame(void);
bool prvsly_test_transmit_interrupt(void);
void prvsly_test_write_register(void (*write)(void), uint8_t value);
}

namespace {

using prvsly::test::Check;

/// The transmitter's mode that sends on the twisted pair port: `0x84`,
/// `TXMODE_ENABLE` with `TXMODE_TPE`, as NeXTSTEP's driver first tries it.
constexpr uint8_t kSendTwistedPair = 0x84;
/// The transmitter's mode that sends on the thin wire port: `0x80`, `TXMODE_ENABLE`.
constexpr uint8_t kSendThinWire = 0x80;
/// The transmitter's mode with the transmitter switched off and the twisted
/// pair port chosen: `0x04`.
constexpr uint8_t kTransmitterOff = 0x04;
/// The transmitter's interrupt mask for ready and 16 collisions: `0x82`, what
/// NeXTSTEP's driver unmasks while it sends.
constexpr uint8_t kMaskReadyAndCollisions = 0x82;
/// The reset register's value that lets the chip run: `0x00`.
constexpr uint8_t kRunning = 0x00;
/// The transmitter's status bit for a frame it gave up after 16 collisions:
/// `0x02` (`TXSTAT_16COLLS`).
constexpr uint8_t kSixteenCollisions = 0x02;
/// The transmitter's status bit for ready to take the next frame: `0x80`
/// (`TXSTAT_READY`).
constexpr uint8_t kReady = 0x80;
/// The checks after which the chip reports a frame it could not send: `16`,
/// one attempt at each.
constexpr int kAttempts = 16;
/// The checks the test makes before it switches the transmitter off: `3`.
constexpr int kChecksBeforeOff = 3;
/// The checks the test makes once the transmitter is on again: `32`, twice
/// the attempts, so a report left over would come within them.
constexpr int kChecksAfterOn = 32;

/**
 * @brief The transmitter's status register as the chip holds it now.
 * @return The register, `0x00` to `0xFF`.
 */
uint8_t TransmitterStatus() {
  prvsly_ethernet_reading reading{};
  prvsly_ethernet_read(&reading);
  return reading.transmitter_status;
}

/**
 * @brief Whether the transmitter's status has a bit set.
 * @param bit The bit, such as `kReady`.
 * @return `true` if it is set.
 */
bool StatusHas(uint8_t bit) {
  return (TransmitterStatus() & bit) != 0;
}

/**
 * @brief Starts a Turbo's chip afresh on a thin wire network, its
 *        transmitter's ready and 16 collisions unmasked, its transmitter in
 *        `mode`, and one frame waiting on the transmit channel.
 * @param mode The transmitter's mode, such as `kSendTwistedPair`.
 */
void StartSending(uint8_t mode) {
  ConfigureParams.System.bTurbo = true;
  ConfigureParams.Ethernet.bEthernetConnected = true;
  ConfigureParams.Ethernet.bTwistedPair = false;
  Ethernet_Reset(true);
  prvsly_test_write_register(EN_Reset_Write, kRunning);
  prvsly_test_write_register(EN_TX_Mask_Write, kMaskReadyAndCollisions);
  prvsly_test_queue_frame();
  prvsly_test_write_register(EN_TX_Mode_Write, mode);
}

/**
 * @brief Makes the chip's periodic checks, as the emulator's event does.
 * @param checks How many.
 */
void RunChecks(int checks) {
  for (int check = 0; check < checks; check++) {
    Ethernet_IO_Handler();
  }
}

/** @brief A frame sent with no network reports 16 collisions and ready at the 16th check, and nothing before. */
void TestNoNetworkReportsAtTheLastAttempt() {
  const char *name = "no network";
  StartSending(kSendTwistedPair);
  RunChecks(1);
  Check(!StatusHas(kSixteenCollisions) && !StatusHas(kReady), name,
        "the first attempt reports neither 16 collisions nor ready");
  Check(!prvsly_test_transmit_interrupt(), name, "the first attempt raises no interrupt");
  RunChecks(kAttempts - 2);
  Check(!StatusHas(kSixteenCollisions) && !StatusHas(kReady), name,
        "the 15th attempt reports neither 16 collisions nor ready");
  RunChecks(1);
  Check(StatusHas(kSixteenCollisions), name, "the 16th attempt reports 16 collisions");
  Check(StatusHas(kReady), name, "the 16th attempt reports ready");
  Check(prvsly_test_transmit_interrupt(), name, "the 16th attempt raises the transmitter's interrupt");
}

/** @brief A transmitter switched off before the 16th attempt makes no more and reports nothing. */
void TestTransmitterOffEndsTheAttempts() {
  const char *name = "transmitter off";
  StartSending(kSendTwistedPair);
  RunChecks(kChecksBeforeOff);
  prvsly_test_write_register(EN_TX_Mode_Write, kTransmitterOff);
  RunChecks(1);
  prvsly_test_write_register(EN_TX_Mode_Write, kSendTwistedPair);
  RunChecks(kChecksAfterOn);
  Check(!StatusHas(kSixteenCollisions), name, "no 16 collisions come after the transmitter was off");
  Check(!prvsly_test_transmit_interrupt(), name, "no interrupt comes after the transmitter was off");
}

/** @brief A frame sent on thin wire reports ready at the check that sends it. */
void TestThinWireReportsAtOnce() {
  const char *name = "thin wire";
  StartSending(kSendThinWire);
  RunChecks(1);
  Check(StatusHas(kReady), name, "the check that sends the frame reports ready");
  Check(!StatusHas(kSixteenCollisions), name, "a frame sent reports no collisions");
}

}  // namespace

/**
 * @brief Runs every test.
 * @return `0` if every check held, `1` if any failed.
 */
int main() {
  TestNoNetworkReportsAtTheLastAttempt();
  TestTransmitterOffEndsTheAttempts();
  TestThinWireReportsAtOnce();
  return prvsly::test::Finish();
}
