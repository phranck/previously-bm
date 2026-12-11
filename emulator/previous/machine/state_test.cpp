/**
 * @file state_test.cpp
 * @brief Tests the published run with its dialog and its screen, the F12
 *        menu's state, the notifications posted and the latest speed reading
 *        (`state.hpp`).
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/state.hpp"

#include "core/next/next_dialog.hpp"
#include "core/next/next_screen.hpp"
#include "core/testing/check.hpp"
#include "emulator/dimension/i860_faults.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace {

using prvsly::machine::DialogOf;
using prvsly::machine::LatestRun;
using prvsly::machine::LatestSettings;
using prvsly::machine::LatestSpeed;
using prvsly::machine::MenuShown;
using prvsly::machine::NextRun;
using prvsly::machine::NoteNotificationPosted;
using prvsly::machine::NoteRunProgress;
using prvsly::machine::NotificationCounts;
using prvsly::machine::NotificationsPosted;
using prvsly::machine::NoteScreen;
using prvsly::machine::NoteStartDiskCheck;
using prvsly::machine::PublishSettings;
using prvsly::machine::PublishSpeed;
using prvsly::machine::RunProgress;
using prvsly::machine::SetDialog;
using prvsly::machine::SetMenuShown;
using prvsly::machine::SettingsReading;
using prvsly::machine::SpeedReading;
using prvsly::next::Dialog;
using prvsly::next::Screen;
using prvsly::test::Check;

/// A run that the tests publish: running and ready, started `3` times, the last at `12.5` s.
constexpr RunProgress kStarted{.running = true, .ready = true, .starts = 3, .switched_on_at = 12.5};
/// The screen mode the published settings name: `1`.
constexpr int kScreenMode = 1;
/// The slot of the NeXTdimension that holds the console in them: `2`.
constexpr int kDimensionSlot = 2;
/// The disk image their first drive holds: `"/disks/nextstep-3.3.img"`.
constexpr std::string_view kDiskImage = "/disks/nextstep-3.3.img";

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

/** @brief No settings before the first publication but the defaults, and then the latest, whole. */
void TestSettingsPublication() {
  Check(LatestSettings() == SettingsReading{}, "state", "before the first publication the settings are the defaults");
  SettingsReading shown{.mode = kScreenMode,
                        .single_mode_slot = kDimensionSlot,
                        .console_slot = kDimensionSlot,
                        .dimension_present = true,
                        .dimension_video_enabled = true};
  shown.next.dimension = true;
  Check(shown.next.drives.front().image.Set(kDiskImage), "state", "the test image fits a path");
  PublishSettings(shown);
  Check(LatestSettings() == shown, "state", "a publication is read back whole, its drives and its display with it");
}

/** @brief The Control Board shows only between the two notes of its turn. */
void TestMenuShown() {
  Check(!MenuShown(), "state", "no menu shows at the start");
  SetMenuShown(true);
  Check(MenuShown(), "state", "a menu whose picture shows is reported");
  SetMenuShown(false);
  Check(!MenuShown(), "state", "and no longer once it closed");
}

/** @brief Each kind of notification posted is counted apart from the others. */
void TestNotificationsPosted() {
  const NotificationCounts none = NotificationsPosted();
  Check(none.admin == 0 && none.missing_disk == 0 && none.previous == 0, "state", "no notification is counted at the start");
  NoteNotificationPosted(PRVSLY_NOTICE_ADMIN);
  NoteNotificationPosted(PRVSLY_NOTICE_ADMIN);
  NoteNotificationPosted(PRVSLY_NOTICE_MISSING_DISK);
  const NotificationCounts posted = NotificationsPosted();
  Check(posted.admin == 2 && posted.missing_disk == 1 && posted.previous == 0, "state",
        "each notification posted is counted with its own kind");
  NoteNotificationPosted(PRVSLY_NOTICE_PREVIOUS);
  Check(NotificationsPosted().previous == 1 && NotificationsPosted().admin == posted.admin, "state",
        "and Previous's own apart from the admin's");
}

/**
 * @brief Whether a run's progress is the one expected.
 * @param progress What was read.
 * @param expected What was published.
 * @return `true` where every part matches.
 */
bool SameProgress(const RunProgress &progress, const RunProgress &expected) {
  return progress.running == expected.running && progress.ready == expected.ready && progress.starts == expected.starts &&
         progress.switched_on_at == expected.switched_on_at;
}

/** @brief Before anything is published, the run is a cold reset before the CPU's main run, not yet started. */
void TestColdResetPrecedesTheMainRun() {
  const NextRun run = LatestRun();
  Check(run.dialog == Dialog::Starting && SameProgress(run.progress, RunProgress{}), "state",
        "a cold reset precedes the CPU's main run, and the NeXT has not started");
  Check(run.screen == Screen::Other, "state", "and its picture is neither the Workspace nor the Power panel");
}

/** @brief A start-disk check returns to Starting until the CPU enters its main run. */
void TestStartCheckPrecedesTheMainRun() {
  SetDialog(Dialog::NoStartDiskScsi);
  NoteStartDiskCheck();
  Check(LatestRun().dialog == Dialog::Starting, "state", "leaving a start-disk check does not claim the Workspace or no dialog");
}

/** @brief Every kind of missing start disk has a distinct value. */
void TestEveryStartDiskMapsToItsOwnDialog() {
  Check(DialogOf(PRVSLY_START_DISK_SCSI) == Dialog::NoStartDiskScsi, "state", "SCSI has its own dialog");
  Check(DialogOf(PRVSLY_START_DISK_OPTICAL) == Dialog::NoStartDiskOptical, "state", "optical has its own dialog");
  Check(DialogOf(PRVSLY_START_DISK_FLOPPY) == Dialog::NoStartDiskFloppy, "state", "floppy has its own dialog");
  Check(DialogOf(PRVSLY_START_DISK_SCSI) != Dialog::NoStartDiskOptical && DialogOf(PRVSLY_START_DISK_OPTICAL) != Dialog::NoStartDiskFloppy, "state",
        "the start devices never share a dialog value");
}

/** @brief Every dialog the emulator sets is the one published, without a screenshot. */
void TestEveryDialogIsPublished() {
  constexpr std::array kDialogs{Dialog::NoStartDiskScsi, Dialog::NoStartDiskOptical, Dialog::NoStartDiskFloppy, Dialog::SwitchedOff,
                                Dialog::Halted,          Dialog::Stopped,            Dialog::None};
  bool every_one_published = true;
  for (const Dialog dialog : kDialogs) {
    SetDialog(dialog);
    every_one_published = every_one_published && LatestRun().dialog == dialog;
  }
  Check(every_one_published, "state", "each dialog set is the one read");
}

/** @brief The run's progress and its dialog are published together, and a change of one keeps the other. */
void TestProgressAndDialogArePublishedTogether() {
  SetDialog(Dialog::None);
  NoteRunProgress(kStarted);
  const NextRun started = LatestRun();
  Check(SameProgress(started.progress, kStarted) && started.dialog == Dialog::None, "state",
        "a published run is read back with the dialog it was published with");
  SetDialog(Dialog::SwitchedOff);
  const NextRun switched_off = LatestRun();
  Check(SameProgress(switched_off.progress, kStarted) && switched_off.dialog == Dialog::SwitchedOff, "state",
        "a new dialog keeps the run's progress");
  NoteRunProgress({.running = false, .ready = true, .starts = kStarted.starts, .switched_on_at = kStarted.switched_on_at});
  const NextRun stopped = LatestRun();
  Check(!stopped.progress.running && stopped.progress.ready && stopped.dialog == Dialog::SwitchedOff, "state",
        "and new progress keeps the dialog");
}

/** @brief A screen noted is published with the run, and a change of the run's dialog or progress sets it back. */
void TestScreenIsPublishedUntilTheRunChanges() {
  SetDialog(Dialog::None);
  NoteRunProgress(kStarted);
  Check(LatestRun().screen == Screen::Other, "state", "a run whose picture was not looked at shows neither");
  NoteScreen(Screen::Workspace);
  const NextRun workspace = LatestRun();
  Check(workspace.screen == Screen::Workspace && SameProgress(workspace.progress, kStarted) && workspace.dialog == Dialog::None, "state",
        "a screen noted is published with the run's progress and its dialog");
  NoteScreen(Screen::PowerPanel);
  Check(LatestRun().screen == Screen::PowerPanel, "state", "the next screen noted replaces it");
  SetDialog(Dialog::SwitchedOff);
  Check(LatestRun().screen == Screen::Other, "state", "a new dialog sets the screen back to neither");
  NoteScreen(Screen::Workspace);
  NoteRunProgress(kStarted);
  Check(LatestRun().screen == Screen::Other, "state", "and so does new progress");
}

}  // namespace

/**
 * @brief Runs every state test.
 * @return The check framework's result.
 */
int main() {
  TestColdResetPrecedesTheMainRun();
  TestStartCheckPrecedesTheMainRun();
  TestEveryStartDiskMapsToItsOwnDialog();
  TestEveryDialogIsPublished();
  TestProgressAndDialogArePublishedTogether();
  TestScreenIsPublishedUntilTheRunChanges();
  TestSpeedPublication();
  TestSettingsPublication();
  TestMenuShown();
  TestNotificationsPosted();
  return prvsly::test::Finish();
}
