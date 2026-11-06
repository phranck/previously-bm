/**
 * @file state_test.cpp
 * @brief Tests the structured dialog state (`state.hpp`).
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/state.hpp"

#include "core/testing/check.hpp"

#include <string_view>

namespace {

using prvsly::machine::CurrentDialog;
using prvsly::machine::Dialog;
using prvsly::machine::DialogName;
using prvsly::machine::DialogOf;
using prvsly::machine::NoteStartDiskCheck;
using prvsly::machine::SetDialog;
using prvsly::test::Check;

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
  return prvsly::test::Finish();
}
