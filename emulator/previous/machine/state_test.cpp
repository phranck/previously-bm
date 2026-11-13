/**
 * @file state_test.cpp
 * @brief Tests the structured dialog state, the F12 menu's and the latest
 *        speed reading (`state.hpp`).
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/state.hpp"

#include "core/testing/check.hpp"
#include "emulator/dimension/i860_faults.hpp"

#include <cstdint>
#include <optional>
#include <string_view>

namespace {

using prvsly::machine::CurrentDialog;
using prvsly::machine::Dialog;
using prvsly::machine::DialogName;
using prvsly::machine::DialogOf;
using prvsly::machine::LatestSpeed;
using prvsly::machine::MenuShown;
using prvsly::machine::NoteStartDiskCheck;
using prvsly::machine::PublishSpeed;
using prvsly::machine::SetDialog;
using prvsly::machine::SetMenuShown;
using prvsly::machine::SpeedReading;
using prvsly::test::Check;

/// The first published reading's time: `1000000` microseconds.
constexpr std::uint64_t kFirstMicroseconds = 1000000;
/// The second's: `2000000`.
constexpr std::uint64_t kSecondMicroseconds = 2000000;
/// The m68k's count in the first: `25000000`.
constexpr std::uint64_t kFirstM68k = 25000000;
/// In the second: `50000000`.
constexpr std::uint64_t kSecondM68k = 50000000;
/// The m68k's clock in both: `25` MHz.
constexpr int kM68kMegahertz = 25;
/// The i860's count in the second, which has a board: `33000000`.
constexpr std::uint64_t kSecondI860 = 33000000;
/// The i860's clock in both: `33` MHz.
constexpr int kI860Megahertz = 33;
/// The data access faults the second's i860 has taken: `3`.
constexpr std::uint64_t kSecondDataAccessFaults = 3;
/// The trap instructions it has taken: `5`.
constexpr std::uint64_t kSecondTrapInstructions = 5;
/// Where its last fault, a data access fault, happened: `0xf8001234`.
constexpr std::uint32_t kSecondLastFaultAddress = 0xf8001234U;

/**
 * @brief The faults of the second reading's i860.
 * @return `kSecondDataAccessFaults` data access faults, `kSecondTrapInstructions` trap instructions, and a data access
 *         fault at `kSecondLastFaultAddress` the last.
 */
prvsly::dimension::I860Faults SecondFaults() {
  using prvsly::dimension::FaultIndex;
  using prvsly::dimension::I860Fault;
  prvsly::dimension::I860Faults faults;
  faults.counts.at(FaultIndex(I860Fault::kDataAccess)) = kSecondDataAccessFaults;
  faults.counts.at(FaultIndex(I860Fault::kTrapInstruction)) = kSecondTrapInstructions;
  faults.last = I860Fault::kDataAccess;
  faults.last_address = kSecondLastFaultAddress;
  return faults;
}

/** @brief No reading before the first publication, and then the latest, whole, with its board or without. */
void TestSpeedPublication() {
  Check(!LatestSpeed(), "state", "no speed reading before the first publication");
  PublishSpeed({.uptime_microseconds = kFirstMicroseconds,
                .m68k_cycles = kFirstM68k,
                .m68k_megahertz = kM68kMegahertz,
                .i860_cycles = std::nullopt,
                .i860_megahertz = kI860Megahertz});
  const std::optional<SpeedReading> first = LatestSpeed();
  Check(first && first->uptime_microseconds == kFirstMicroseconds && first->m68k_cycles == kFirstM68k &&
            first->m68k_megahertz == kM68kMegahertz && !first->i860_cycles && first->i860_megahertz == kI860Megahertz &&
            !first->i860_halted && first->i860_faults == prvsly::dimension::I860Faults{},
        "state", "a published reading without a board is read back as it was");
  PublishSpeed({.uptime_microseconds = kSecondMicroseconds,
                .m68k_cycles = kSecondM68k,
                .m68k_megahertz = kM68kMegahertz,
                .i860_cycles = kSecondI860,
                .i860_megahertz = kI860Megahertz,
                .i860_halted = true,
                .i860_faults = SecondFaults()});
  const std::optional<SpeedReading> second = LatestSpeed();
  Check(second && second->uptime_microseconds == kSecondMicroseconds && second->m68k_cycles == kSecondM68k &&
            second->i860_cycles == kSecondI860,
        "state", "the next replaces it, its board's count with it");
  Check(second && second->i860_halted && second->i860_faults == SecondFaults(), "state",
        "and its i860's halt and every count of its faults with the last fault and its address");
}

/** @brief The F12 menu shows only between the two notes of its turn. */
void TestMenuShown() {
  Check(!MenuShown(), "state", "no menu shows at the start");
  SetMenuShown(true);
  Check(MenuShown(), "state", "a menu whose picture shows is reported");
  SetMenuShown(false);
  Check(!MenuShown(), "state", "and no longer once it closed");
}

/** @brief A cold reset starts in the structured starting state. */
void TestColdResetPrecedesTheMainRun() {
  Check(CurrentDialog() == Dialog::Starting, "state", "a cold reset precedes the CPU's main run");
  Check(DialogName(CurrentDialog()) == std::string_view("starting"), "state", "and that state is named starting");
}

/** @brief A start-disk check returns to Starting until the CPU enters its main run. */
void TestStartCheckPrecedesTheMainRun() {
  SetDialog(Dialog::NoStartDiskScsi);
  NoteStartDiskCheck();
  Check(CurrentDialog() == Dialog::Starting, "state", "leaving a start-disk check does not claim the Workspace or no dialog");
}

/** @brief Every kind of missing start disk has a distinct value. */
void TestEveryStartDiskMapsToItsOwnDialog() {
  Check(DialogOf(PRVSLY_START_DISK_SCSI) == Dialog::NoStartDiskScsi, "state", "SCSI has its own dialog");
  Check(DialogOf(PRVSLY_START_DISK_OPTICAL) == Dialog::NoStartDiskOptical, "state", "optical has its own dialog");
  Check(DialogOf(PRVSLY_START_DISK_FLOPPY) == Dialog::NoStartDiskFloppy, "state", "floppy has its own dialog");
  Check(DialogOf(PRVSLY_START_DISK_SCSI) != Dialog::NoStartDiskOptical && DialogOf(PRVSLY_START_DISK_OPTICAL) != Dialog::NoStartDiskFloppy, "state",
        "the start devices never share a dialog value");
}

/** @brief Every dialog transition has a stable structured name. */
void TestDialogChangesAndNames() {
  SetDialog(Dialog::NoStartDiskScsi);
  Check(CurrentDialog() == Dialog::NoStartDiskScsi && DialogName(CurrentDialog()) == std::string_view("no_start_disk_scsi"), "state",
        "No Start Disk is reported without a screenshot");
  SetDialog(Dialog::NoStartDiskOptical);
  Check(DialogName(CurrentDialog()) == std::string_view("no_start_disk_optical"), "state", "the optical dialog is named");
  SetDialog(Dialog::NoStartDiskFloppy);
  Check(DialogName(CurrentDialog()) == std::string_view("no_start_disk_floppy"), "state", "the floppy dialog is named");
  SetDialog(Dialog::SwitchedOff);
  Check(CurrentDialog() == Dialog::SwitchedOff && DialogName(CurrentDialog()) == std::string_view("switched_off"), "state", "switched off is named");
  SetDialog(Dialog::Halted);
  Check(CurrentDialog() == Dialog::Halted && DialogName(CurrentDialog()) == std::string_view("halted"), "state", "a halted CPU is named");
  SetDialog(Dialog::Stopped);
  Check(CurrentDialog() == Dialog::Stopped && DialogName(CurrentDialog()) == std::string_view("stopped"), "state", "a general stop is named");
  SetDialog(Dialog::None);
  Check(CurrentDialog() == Dialog::None && DialogName(CurrentDialog()) == std::string_view("none"), "state", "a running NeXT has no dialog");
}

}  // namespace

/**
 * @brief Runs every structured-dialog state test.
 * @return The check framework's result.
 */
int main() {
  TestColdResetPrecedesTheMainRun();
  TestStartCheckPrecedesTheMainRun();
  TestEveryStartDiskMapsToItsOwnDialog();
  TestDialogChangesAndNames();
  TestSpeedPublication();
  TestMenuShown();
  return prvsly::test::Finish();
}
