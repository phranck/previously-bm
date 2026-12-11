/**
 * @file requests_test.cpp
 * @brief Tests the requests to the emulator against a controlled screen and
 *        clock, and posted on one thread while another takes them up.
 *
 * The module builds it twice: as `requests_test` with AddressSanitizer and
 * UndefinedBehaviorSanitizer, and as `requests_threads_test` with
 * ThreadSanitizer, which reports any data race between the two threads.
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/blank_disks.hpp"
#include "emulator/previous/machine/machine_internal.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "emulator/previous/machine/next_settings.hpp"
#include "emulator/previous/machine/state.hpp"

#include "core/next/next_shutdown.hpp"
#include "core/testing/check.hpp"
#include "core/text/copy_text.hpp"
#include "emulator/previous/input/next_input.h"
#include "host/admin.h"
#include "host/clock.h"
#include "host/log.h"
#include "host/system.h"

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <unistd.h>

namespace {

constexpr const char *kName = "shutdown requests";
double s_Now = 0.0;
bool s_Running = true;
bool s_Panel = false;
unsigned s_PowerKeys = 0;
unsigned s_Reboots = 0;
unsigned s_PowerOffs = 0;
unsigned s_SyncCalls = 0;
bool s_SyncSucceeds = true;
unsigned s_Starts = 0;
unsigned s_Closes = 0;
prvsly::machine::NextSettings s_Settings;
prvsly::machine::NextSettings s_Chosen;
prvsly::machine::NextSettings s_Shown;
prvsly::machine::AfterSettings s_After = prvsly::machine::AfterSettings::Nothing;
unsigned s_BlankCalls = 0;
std::uint64_t s_BlankBytes = 0;
prvsly::machine::BlankOutcome s_BlankOutcome = prvsly::machine::BlankOutcome::Made;
std::vector<int> s_Keys;
/// How often the admin's start count was reset (`prvsly_admin_reset_starts()`);
/// `0` at the start.
unsigned s_StartResets = 0;
/// What `prvsly_admin_reset_starts()` answers: `1`, the default, once the
/// card holds `starts=0`; `0` for a card that refused.
int s_StartResetAnswer = 1;
/// Whether the Pi was restarted or switched off without the start count reset
/// just before; `false` at the start.
bool s_PowerWithoutReset = false;
/// How often the admin's sessions were kept for a restart
/// (`prvsly_admin_keep_sessions()`); `0` at the start.
unsigned s_SessionKeeps = 0;
/// What `prvsly_admin_keep_sessions()` answers: `2`, the default, two
/// sessions kept; `-1` for a card that refused.
int s_KeepAnswer = 2;
/// `s_SessionKeeps` at the last restart or switching off of the Pi; `0` at
/// the start.
unsigned s_KeepsAtLastPower = 0;
/// Whether the Pi was restarted without its admin's sessions kept just
/// before; `false` at the start.
bool s_RebootWithoutKeep = false;
/// Whether the Pi was switched off with its admin's sessions kept since the
/// last restart or switching off; `false` at the start.
bool s_PowerOffWithKeep = false;
/// The settings held for the NeXT's next start, which `NextStartSettings()`
/// gives while `s_Held` is set; Previous's defaults at the start.
CNF_PARAMS s_HeldParams{};
/// Whether settings are held for the next start (`s_HeldParams`); `false`,
/// `ConfigureParams` alone, at the start.
bool s_Held = false;
/// How often the settings in `previous.cfg` were held for the next start
/// (`HoldFileSettings()`); `0` at the start.
unsigned s_FileHolds = 0;
/// The line the requests logged last (`prvsly_log()`); empty at the start. Only the thread that takes the requests up
/// logs, so `TestRequestsAcrossThreads()` writes it from its emulator's thread alone.
std::string s_LastLog;
/// Every line the requests logged, one after another, each ended by a line
/// feed (`prvsly_log()`); empty at the start. Written where `s_LastLog` is.
std::string s_Logged;

/**
 * @brief Notes a restart or a switching off of the Pi, and whether the start
 *        count was reset for it first.
 * @param power The count the transition adds to, `s_Reboots` or `s_PowerOffs`.
 */
void NotePower(unsigned &power) {
  ++power;
  s_PowerWithoutReset = s_PowerWithoutReset || s_StartResets != s_Reboots + s_PowerOffs;
}

/// The drive requests the admin's thread posts while the emulator's thread
/// takes them up: `2000`.
constexpr unsigned kDrivesAcrossThreads = 2000;
/// How often a number repeats in its drive request's image path: `40`, so
/// the path is long enough for a torn copy to show.
constexpr unsigned kPathRepeats = 40;
/// Every how many drive requests one is write protected: every `2`nd.
constexpr unsigned kProtectedEvery = 2;
/// Every how many drive requests the admin's thread also asks the NeXT to
/// start again: every `100`th.
constexpr unsigned kRestartEvery = 100;
/// The NeXTdimension's largest memory, 64 MB: `3`, its place in the F12
/// slider's 4, 16, 32 and 64 MB.
constexpr std::size_t kLargestDimensionMemory = 3;
/// The Pi restarts asked one after another from the Control Board: `3`, one more
/// than the admin's starts without proof that hold it off
/// (`admin::kStartsLimit`).
constexpr unsigned kRestartsInARow = 3;
/// The NeXTdimension ROM a change names: `"/roms/ND_step1_v43.BIN"`.
constexpr std::string_view kDimensionRom = "/roms/ND_step1_v43.BIN";

void TestSettingsWaitForTheirPanelAndShutdown() {
  prvsly::machine::RequestSettingsStart();
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_PowerKeys == 1 && s_Keys.empty(), kName, "settings press Power and leave another window alone");
  s_Now += prvsly::next::NextShutdown::kPanelLookSeconds;
  s_Panel = true;
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_Keys == std::vector<int>{PRVSLY_USAGE_RETURN}, kName, "the recognized Power panel gets Return");
  s_Now += 1.0;
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_Keys.size() == 1, kName, "the same panel is not answered again on the next tick");
  s_Panel = false;
  s_Now += prvsly::next::NextShutdown::kWaitSeconds;
  prvsly::machine::HandleRequests();
  s_Running = false;
  prvsly::test::Check(prvsly::machine::FinishShutdown() && !prvsly::machine::FinishShutdown(), kName,
                      "a late shutdown starts the NeXT with its settings once");
  prvsly::test::Check(s_Reboots == 0 && s_PowerOffs == 0, kName, "the Pi stays on for a settings start");
}

void TestPhysicalPowerLeavesThePanelForThePerson() {
  s_Running = true;
  s_Panel = true;
  s_Keys.clear();
  prvsly_next_press_power();
  prvsly::machine::HandleRequests();
  s_Now += 10.0;
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_PowerKeys == 2 && s_Keys.empty(), kName, "a physical Power press leaves its panel for the person");
  s_Running = false;
  static_cast<void>(prvsly::machine::FinishShutdown());
  prvsly::test::Check(s_PowerOffs == 1, kName, "the Pi switches off once the person shuts the NeXT down");
}

void TestRequestedRestartAnswersAndWaits() {
  s_Running = true;
  s_Keys.clear();
  prvsly_next_request_power(PRVSLY_POWER_RESTART);
  prvsly::machine::HandleRequests();
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_Keys == std::vector<int>{PRVSLY_USAGE_RETURN} && s_Reboots == 0, kName,
                      "a requested Pi restart answers the panel and waits for shutdown");
  s_Running = false;
  static_cast<void>(prvsly::machine::FinishShutdown());
  prvsly::test::Check(s_Reboots == 1, kName, "the Pi restarts after the NeXT switched itself off");
}

void TestOtherRequestsKeepTheirOrder() {
  using prvsly::machine::AfterSettings;
  using prvsly::next::ScsiDevice;
  s_Closes = 0;
  s_Settings = prvsly::machine::NextSettings{};
  prvsly_next_request_start_from(nullptr);
  prvsly::test::Check(prvsly_next_pending_requests() == 0, kName, "a null start path queues nothing");
  s_Settings.drives.at(0) = {.device = ScsiDevice::CdRom, .write_protected = true};
  prvsly_next_request_start_from("first.img");
  prvsly_next_request_start_from("ignored.img");
  prvsly::test::Check(prvsly_next_pending_requests() != 0, kName, "a start from an image is pending");
  prvsly::machine::HandleRequests();
  const prvsly::machine::DriveSettings &started = s_Chosen.drives.at(0);
  prvsly::test::Check(s_Closes == 1 && started.image.View() == "first.img", kName, "the first queued disk starts the NeXT");
  prvsly::test::Check(started.device == ScsiDevice::HardDisk && started.inserted && started.write_protected &&
                          s_Chosen.start_from == prvsly::next::StartDeviceOf(prvsly::next::BootDevice::ScsiDisk) &&
                          s_After == AfterSettings::RestartNext && s_Shown.drives.at(0).device == ScsiDevice::CdRom,
                      kName, "it goes in as an inserted hard disk that keeps its protection, and the NeXT starts from SCSI at once, as Restart NeXT starts it");
  prvsly::test::Check(prvsly_next_request_drive(7, PRVSLY_DRIVE_HARD_DISK, "bad.img", 1) == 0 &&
                      prvsly_next_request_drive(0, 99, "bad.img", 1) == 0, kName, "invalid drives are refused");
  prvsly::test::Check(prvsly_next_request_drive(0, PRVSLY_DRIVE_HARD_DISK, nullptr, 1) == 1 &&
                      prvsly_next_request_drive(0, PRVSLY_DRIVE_CD_ROM, "ignored.iso", 0) == 0, kName,
                      "only one drive request waits");
  prvsly::test::Check(prvsly_next_pending_requests() != 0, kName, "a queued drive request is visible as pending");
  prvsly::machine::HandleRequests();
  prvsly::test::Check(prvsly_next_pending_requests() == 0, kName, "taking up the drive request clears its pending state");
  prvsly::test::Check(s_Closes == 2 && s_After == AfterSettings::Nothing && !s_Chosen.drives.at(0).inserted &&
                          s_Chosen.drives.at(0).image.View().empty() && s_Chosen.drives.at(0).write_protected,
                      kName, "an empty protected drive goes through the F12 settings path");
  static_cast<void>(prvsly_next_request_drive(0, PRVSLY_DRIVE_CD_ROM, "disc.iso", PRVSLY_DRIVE_KEEP_PROTECTION));
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_Closes == 3 && s_Chosen.drives.at(0).device == ScsiDevice::CdRom && s_Chosen.drives.at(0).inserted &&
                          s_Chosen.drives.at(0).image.View() == "disc.iso" && s_Chosen.drives.at(0).write_protected,
                      kName, "a later disc keeps the drive's protection");
  const std::string too_long(prvsly::next::kCardPathBytes, 'a');
  static_cast<void>(prvsly_next_request_drive(1, PRVSLY_DRIVE_CD_ROM, too_long.c_str(), 1));
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_Closes == 3 && s_LastLog.starts_with("the image for a SCSI drive does not fit a drive: "), kName,
                      "an image whose path does not fit a drive changes nothing, and the log says so");
  s_Running = true;
  prvsly_next_request_switch_off();
  prvsly::test::Check(prvsly_next_pending_requests() != 0, kName, "switching a running NeXT off is pending");
  prvsly::machine::HandleRequests();
  prvsly::test::Check(!s_Running, kName, "the NeXT is switched off at once when asked");
  prvsly_next_request_switch_off();
  prvsly::machine::RequestSettingsStart();
  prvsly::test::Check(prvsly_next_pending_requests() == 0, kName, "requests for a running NeXT do not wake a stopped one");
  prvsly::machine::HandleRequests();
  prvsly_next_request_restart();
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_Starts == 1, kName, "a requested start wakes it");
}

void TestDriveConnectionAndEject() {
  using prvsly::machine::AfterSettings;
  using prvsly::machine::DriveSettings;
  using prvsly::next::ScsiDevice;
  s_Closes = 0;
  s_Settings = prvsly::machine::NextSettings{};
  const auto fill = [](DriveSettings &drive, ScsiDevice device, std::string_view image, bool connected = false) {
    drive.device = device;
    drive.connected = connected;
    drive.inserted = true;
    drive.write_protected = true;
    static_cast<void>(drive.image.Set(image));
  };
  fill(s_Settings.drives.at(0), ScsiDevice::HardDisk, "/disks/nextstep.img");
  fill(s_Settings.drives.at(1), ScsiDevice::CdRom, "/disks/developer.iso");
  fill(s_Settings.drives.at(7), ScsiDevice::None, "/disks/work.od", true);
  fill(s_Settings.drives.at(9), ScsiDevice::None, "/disks/blank.fd", true);
  prvsly::test::Check(prvsly_next_request_drive_connection(7, 0) == 1, kName, "an optical disconnect is accepted");
  prvsly::test::Check(prvsly_next_pending_requests() != 0, kName, "the connection change is pending");
  prvsly::machine::HandleRequests();
  const DriveSettings &disconnected = s_Chosen.drives.at(7);
  prvsly::test::Check(s_Closes == 1 && s_After == AfterSettings::Nothing && s_Shown.drives.at(7).inserted && !disconnected.connected && !disconnected.inserted &&
                          disconnected.image.View().empty() && !disconnected.write_protected && prvsly_next_pending_requests() == 0,
                      kName, "an optical disconnect uses the F12 settings path and empties the drive");
  prvsly::test::Check(prvsly_next_request_drive_connection(7, 1) == 1, kName, "an optical reconnect is accepted");
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_Closes == 2 && s_Chosen.drives.at(7).connected && !s_Chosen.drives.at(7).inserted, kName, "an optical drive reconnects empty");
  fill(s_Settings.drives.at(7), ScsiDevice::None, "/disks/work.od", true);
  prvsly::test::Check(prvsly_next_request_drive_connection(7, 1) == 1, kName, "keeping an optical drive connected is accepted");
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_Closes == 3 && s_Chosen.drives.at(7).inserted && s_Chosen.drives.at(7).image.View() == "/disks/work.od" &&
                          s_Chosen.drives.at(7).write_protected,
                      kName, "connecting an already connected drive keeps its image and protection");
  prvsly::test::Check(prvsly_next_request_eject(7) == 1, kName, "an optical eject is accepted");
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_Closes == 4 && s_After == AfterSettings::Nothing && s_Chosen.drives.at(7).connected && !s_Chosen.drives.at(7).inserted &&
                          s_Chosen.drives.at(7).image.View().empty() && !s_Chosen.drives.at(7).write_protected,
                      kName, "an optical eject keeps the connection and clears the image and protection");
  prvsly::test::Check(prvsly_next_request_drive_connection(9, 0) == 1, kName, "a floppy disconnect is accepted");
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_Closes == 5 && !s_Chosen.drives.at(9).connected && !s_Chosen.drives.at(9).inserted &&
                          s_Chosen.drives.at(9).image.View().empty() && !s_Chosen.drives.at(9).write_protected,
                      kName, "a floppy disconnect uses the F12 settings path and empties the drive");
  prvsly::test::Check(prvsly_next_request_drive_connection(9, 1) == 1, kName, "a floppy reconnect is accepted");
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_Closes == 6 && s_Chosen.drives.at(9).connected && !s_Chosen.drives.at(9).inserted, kName, "a floppy drive reconnects empty");
  fill(s_Settings.drives.at(9), ScsiDevice::None, "/disks/blank.fd", true);
  prvsly::test::Check(prvsly_next_request_eject(9) == 1, kName, "a floppy eject is accepted");
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_Closes == 7 && s_Chosen.drives.at(9).connected && !s_Chosen.drives.at(9).inserted &&
                          s_Chosen.drives.at(9).image.View().empty() && !s_Chosen.drives.at(9).write_protected,
                      kName, "a floppy eject keeps the connection and clears the image and protection");
  prvsly::test::Check(prvsly_next_request_eject(0) == 1, kName, "a hard disk eject is accepted");
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_Closes == 8 && s_Chosen.drives.at(0).device == ScsiDevice::HardDisk && !s_Chosen.drives.at(0).inserted &&
                          s_Chosen.drives.at(0).image.View().empty() && !s_Chosen.drives.at(0).write_protected,
                      kName, "a hard disk eject leaves its kind to the F12 settings path");
  prvsly::test::Check(prvsly_next_request_eject(1) == 1, kName, "a CD eject is accepted");
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_Closes == 9 && s_Chosen.drives.at(1).device == ScsiDevice::CdRom && !s_Chosen.drives.at(1).inserted &&
                          s_Chosen.drives.at(1).image.View().empty() && !s_Chosen.drives.at(1).write_protected,
                      kName, "a CD eject keeps the target's kind");
  prvsly::test::Check(prvsly_next_request_drive_connection(6, 0) == 0 && prvsly_next_request_drive_connection(10, 0) == 0 &&
                          prvsly_next_request_eject(10) == 0 && s_Closes == 9 && prvsly_next_pending_requests() == 0,
                      kName, "invalid drive actions are refused without pending work");
  prvsly::test::Check(prvsly_next_request_drive_connection(7, 0) == 1 && prvsly_next_request_drive_connection(8, 0) == 0, kName,
                      "only one connection request waits");
  prvsly::machine::HandleRequests();
  prvsly::test::Check(prvsly_next_request_eject(0) == 1 && prvsly_next_request_eject(1) == 0, kName, "only one eject request waits");
  prvsly::machine::HandleRequests();
}

void TestBlankFloppy() {
  s_BlankCalls = 0;
  s_BlankOutcome = prvsly::machine::BlankOutcome::Made;
  s_Closes = 0;
  s_Settings = prvsly::machine::NextSettings{};
  prvsly::test::Check(prvsly_next_request_blank_floppy(1474560, 1) == 1 && prvsly_next_request_blank_floppy(737280, 0) == 0, kName,
                      "only one blank floppy request waits");
  prvsly::test::Check(prvsly_next_pending_requests() != 0, kName, "a blank floppy request is pending");
  prvsly::machine::HandleRequests();
  const prvsly::machine::DriveSettings &made = s_Chosen.drives.at(9);
  prvsly::test::Check(s_BlankCalls == 1 && s_BlankBytes == 1474560 && s_Closes == 1 && s_After == prvsly::machine::AfterSettings::Nothing &&
                          made.connected && made.inserted && made.image.View() == "/disks/blank1440.fd" && made.write_protected &&
                          prvsly_next_pending_requests() == 0,
                      kName, "a blank floppy is made and inserted with protection through the F12 settings path");
  s_BlankOutcome = prvsly::machine::BlankOutcome::NotCreated;
  prvsly::test::Check(prvsly_next_request_blank_floppy(737280, 0) == 1, kName, "a 720 KB blank floppy is accepted");
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_BlankCalls == 2 && s_BlankBytes == 737280 && s_Closes == 1 && prvsly_next_pending_requests() == 0, kName,
                      "a failed blank floppy does not change the drive settings");
  s_BlankOutcome = prvsly::machine::BlankOutcome::Made;
  prvsly::test::Check(prvsly_next_request_blank_floppy(2949120, 0) == 1, kName, "a 2.88 MB blank floppy is accepted");
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_BlankCalls == 3 && s_BlankBytes == 2949120 && s_Closes == 2 && !s_Chosen.drives.at(9).write_protected, kName,
                      "the largest blank floppy can be writable");
  prvsly::test::Check(prvsly_next_request_blank_floppy(1, 0) == 0 && prvsly_next_request_blank_floppy(1474560, 2) == 0 && s_BlankCalls == 3,
                      kName, "an unknown size or protection is refused without creating a file");
}

void TestPowerWithoutARunningNext() {
  s_Running = false;
  prvsly_next_request_power(PRVSLY_POWER_OFF);
  prvsly::test::Check(prvsly_next_pending_requests() != 0, kName, "a Pi power request wakes a wait");
  prvsly::machine::HandleRequests();
  prvsly_next_request_power(PRVSLY_POWER_RESTART);
  prvsly::machine::HandleRequests();
  s_Running = true;
  prvsly_next_request_restart_at_once();
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_PowerOffs == 2 && s_Reboots == 3, kName,
                      "a stopped NeXT needs no shutdown, and restart at once also skips it");
}

void TestLapsedPowerRequests() {
  s_Panel = false;
  for (const int power : {PRVSLY_POWER_OFF, PRVSLY_POWER_RESTART}) {
    prvsly_next_request_power(power);
    prvsly::machine::HandleRequests();
    s_Now += prvsly::next::NextShutdown::kWaitSeconds;
    prvsly::machine::HandleRequests();
    static_cast<void>(prvsly::machine::FinishShutdown());
  }
  prvsly::test::Check(s_PowerOffs == 2 && s_Reboots == 4, kName,
                      "a lapsed power off is dropped while a restart keeps waiting");
}

void TestKioskAnswersOnlyThePanelPresentAtTheTick() {
  s_Running = true;
  s_Panel = false;
  s_Keys.clear();
  prvsly_next_request_panel_answer();
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_Keys.empty(), kName, "a kiosk confirmation leaves another window alone");
  s_Panel = true;
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_Keys.empty(), kName, "a consumed kiosk request does not answer a later panel");
  prvsly_next_request_panel_answer();
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_Keys == std::vector<int>{PRVSLY_USAGE_RETURN}, kName,
                      "the kiosk uses the same recognized panel answer as a menu request");
  s_Running = false;
  prvsly_next_request_panel_answer();
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_Keys.size() == 1, kName, "a stopped NeXT receives no queued kiosk confirmation");
}

/**
 * @brief The kiosk's power key is a request: the emulator's next tick
 *        presses it, and one asked of a stopped NeXT is dropped.
 */
void TestKioskPowerKeyWaitsForTheTick() {
  s_Running = true;
  const unsigned pressed = s_PowerKeys;
  prvsly_next_request_power_key();
  prvsly::test::Check(s_PowerKeys == pressed && prvsly_next_pending_requests() != 0, kName,
                      "the kiosk's power key waits for the emulator's tick");
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_PowerKeys == pressed + 1 && prvsly_next_pending_requests() == 0, kName, "the tick presses the power key once");
  s_Running = false;
  prvsly_next_request_power_key();
  prvsly::test::Check(prvsly_next_pending_requests() == 0, kName, "a power key for a stopped NeXT does not wake it");
  prvsly::machine::HandleRequests();
  s_Running = true;
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_PowerKeys == pressed + 1, kName, "a power key asked while the NeXT was stopped is dropped");
}

/**
 * @brief A NeXTdimension change goes through the Control Board's settings path at
 *        the emulator's next tick: a running NeXT is asked to switch itself
 *        off and starts again with it, as the Machine panel starts it, and
 *        without one the Pi restarts with it.
 */
void TestDimensionGoesThroughTheSettingsPath() {
  s_Closes = 0;
  s_Running = true;
  s_Settings = prvsly::machine::NextSettings{};
  prvsly::next::ImagePath rom;
  prvsly::test::Check(rom.Set(kDimensionRom), kName, "the board's ROM fits a path");
  prvsly::test::Check(prvsly::machine::RequestDimension({.enabled = true, .memory = kLargestDimensionMemory, .rom = rom}) &&
                          !prvsly::machine::RequestDimension({.enabled = false}),
                      kName, "only one NeXTdimension change waits");
  prvsly::test::Check(prvsly_next_pending_requests() != 0 && prvsly::machine::DimensionRequested() && s_Closes == 0, kName,
                      "the change waits for the emulator, pending");
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_Closes == 1 && s_Chosen.dimension && s_Chosen.dimension_memory == kLargestDimensionMemory &&
                          s_Chosen.dimension_rom.View() == kDimensionRom && !s_Shown.dimension &&
                          s_After == prvsly::machine::AfterSettings::Nothing && prvsly_next_pending_requests() == 0,
                      kName, "a running NeXT shuts down and starts again with the board, its memory and its ROM, as the Control Board sets them");
  s_Running = false;
  prvsly::test::Check(prvsly::machine::RequestDimension({.enabled = false}), kName, "the next change is taken");
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_Closes == 2 && !s_Chosen.dimension && s_Shown.dimension && s_Chosen.dimension_rom.View().empty() &&
                          s_After == prvsly::machine::AfterSettings::RestartPi && !prvsly::machine::DimensionRequested(),
                      kName, "without a running NeXT the board is switched off and the Pi restarts with it");
}

/**
 * @brief The machine the admin wrote into `previous.cfg` starts the way the
 *        Control Board's settings do: held for the next start, then a running
 *        NeXT is asked to switch itself off and starts again with them, and
 *        without one the Pi restarts.
 */
void TestFileSettingsStartAsTheMenusDo() {
  s_Running = true;
  s_Panel = false;
  const unsigned power_keys = s_PowerKeys;
  const unsigned reboots = s_Reboots;
  prvsly_next_request_file_settings();
  prvsly::test::Check(prvsly_next_pending_requests() != 0 && prvsly::machine::FileSettingsRequested() && s_FileHolds == 0, kName,
                      "a start with the file's settings waits for the emulator, pending");
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_FileHolds == 1 && s_PowerKeys == power_keys + 1 && s_Reboots == reboots && prvsly_next_pending_requests() == 0 &&
                          !prvsly::machine::FileSettingsRequested(),
                      kName, "a running NeXT holds the file's settings and is asked to switch itself off");
  s_Running = false;
  prvsly::test::Check(prvsly::machine::FinishShutdown() && s_Reboots == reboots, kName, "it starts again with them once it is off, and the Pi stays on");
  prvsly_next_request_file_settings();
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_FileHolds == 2 && s_Reboots == reboots + 1, kName,
                      "without a running NeXT the file's settings are held and the Pi restarts with them");
}

void TestPowerWaitsForTheFilesToSynchronize() {
  s_Running = false;
  const unsigned power_offs = s_PowerOffs;
  const unsigned reboots = s_Reboots;
  const unsigned sync_calls = s_SyncCalls;
  const unsigned resets = s_StartResets;
  s_SyncSucceeds = false;
  prvsly_next_request_power(PRVSLY_POWER_OFF);
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_SyncCalls == sync_calls + 1 && s_PowerOffs == power_offs && s_Reboots == reboots && s_StartResets == resets, kName,
                      "a sync failure takes a controlled path with no power transition, and the start count stays");
  s_SyncSucceeds = true;
  prvsly_next_request_power(PRVSLY_POWER_RESTART);
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_SyncCalls == sync_calls + 2 && s_PowerOffs == power_offs && s_Reboots == reboots + 1, kName,
                      "a successful retry allows the requested transition");
}

/**
 * @brief Every clean restart or switching off of the Pi resets the admin's
 *        start count first, whoever asked for it, so restarts in a row from
 *        the Control Board never hold the admin off; a card that refuses the reset
 *        does not keep the Pi on.
 *
 * The Control Board's Restart Previously and the admin's restart both ask with
 * `prvsly_next_request_power()`, and every test before this one has restarted
 * or switched off the Pi in every way the emulator does it.
 */
void TestEveryPiPowerResetsTheStartsFirst() {
  prvsly::test::Check(s_Reboots + s_PowerOffs > 0 && !s_PowerWithoutReset && s_StartResets == s_Reboots + s_PowerOffs, kName,
                      "every restart and switching off of the Pi resets the admin's start count just before it");
  s_Running = false;
  for (unsigned restart = 0; restart < kRestartsInARow; ++restart) {
    prvsly_next_request_power(PRVSLY_POWER_RESTART);
    prvsly::machine::HandleRequests();
  }
  prvsly::test::Check(!s_PowerWithoutReset && s_StartResets == s_Reboots + s_PowerOffs, kName,
                      "restarts in a row from the Control Board each reset the count");
  const unsigned reboots = s_Reboots;
  s_StartResetAnswer = 0;
  prvsly_next_request_power(PRVSLY_POWER_RESTART);
  prvsly::machine::HandleRequests();
  s_StartResetAnswer = 1;
  prvsly::test::Check(s_Reboots == reboots + 1, kName, "a card that refuses the reset still lets the Pi restart");
}

/**
 * @brief The Pi's restart or switching off is announced from the moment it is
 *        certain until it no longer is (`prvsly_next_power_under_way()`).
 *
 * A request from the Control Board or the admin is certain as it is asked. The
 * power key's is certain only once the NeXT is off, since the person at the
 * Pi may still cancel NeXTSTEP's Power panel. A switching off that lapses and
 * a Pi that stays on because the NeXT's files could not be written are no
 * longer under way.
 */
void TestPowerUnderWayIsAnnounced() {
  s_Running = true;
  s_Panel = false;
  prvsly_next_request_power(PRVSLY_POWER_OFF);
  prvsly::test::Check(prvsly_next_power_under_way() == PRVSLY_POWER_OFF, kName, "a switching off is announced as it is asked");
  prvsly::machine::HandleRequests();
  prvsly::test::Check(prvsly_next_power_under_way() == PRVSLY_POWER_OFF, kName, "and while the NeXT is asked to switch itself off");
  s_Now += prvsly::next::NextShutdown::kWaitSeconds;
  prvsly::machine::HandleRequests();
  prvsly::test::Check(prvsly_next_power_under_way() == PRVSLY_POWER_NONE, kName, "a switching off that lapsed is no longer announced");
  prvsly_next_press_power();
  prvsly::machine::HandleRequests();
  prvsly::test::Check(prvsly_next_power_under_way() == PRVSLY_POWER_NONE, kName, "the power key is not announced while the person may still cancel");
  s_Running = false;
  static_cast<void>(prvsly::machine::FinishShutdown());
  prvsly::test::Check(prvsly_next_power_under_way() == PRVSLY_POWER_OFF, kName, "the power key's switching off is announced once the NeXT is off");
  s_SyncSucceeds = false;
  prvsly_next_request_power(PRVSLY_POWER_RESTART);
  prvsly::test::Check(prvsly_next_power_under_way() == PRVSLY_POWER_RESTART, kName, "a restart is announced as it is asked");
  prvsly::machine::HandleRequests();
  s_SyncSucceeds = true;
  prvsly::test::Check(prvsly_next_power_under_way() == PRVSLY_POWER_NONE, kName, "a Pi that stays on because its files failed is no longer announced");
  prvsly_next_request_restart_at_once();
  prvsly::test::Check(prvsly_next_power_under_way() == PRVSLY_POWER_RESTART, kName, "a restart at once is announced as it is asked");
  prvsly::machine::HandleRequests();
}

/**
 * @brief Every restart of the Pi keeps the admin's sessions just before it,
 *        and no switching off does; a card that refuses them does not keep
 *        the Pi on.
 *
 * Every test before this one has restarted and switched off the Pi in every
 * way the emulator does it.
 */
void TestOnlyARestartKeepsTheSessions() {
  prvsly::test::Check(s_Reboots > 0 && !s_RebootWithoutKeep, kName, "every restart of the Pi keeps the admin's sessions just before it");
  prvsly::test::Check(s_PowerOffs > 0 && !s_PowerOffWithKeep, kName, "no switching off keeps them");
  s_Running = false;
  s_Logged.clear();
  prvsly_next_request_power(PRVSLY_POWER_RESTART);
  prvsly::machine::HandleRequests();
  prvsly::test::Check(s_Logged.find("the admin keeps 2 sessions for the next start\n") != std::string::npos, kName, "the log says how many sessions a restart keeps");
  const unsigned reboots = s_Reboots;
  s_KeepAnswer = -1;
  s_Logged.clear();
  prvsly_next_request_power(PRVSLY_POWER_RESTART);
  prvsly::machine::HandleRequests();
  s_KeepAnswer = 2;
  prvsly::test::Check(s_Reboots == reboots + 1, kName, "a card that refuses the sessions still lets the Pi restart");
  prvsly::test::Check(s_Logged.find("sessions could not be kept") != std::string::npos, kName, "and the log says the sessions were not kept");
}

/**
 * @brief Writes a file with a text in it.
 * @param path The file.
 * @param text What it holds.
 */
void WriteFile(const std::filesystem::path &path, std::string_view text) {
  std::ofstream file(path, std::ios::binary | std::ios::trunc);
  file << text;
}

/**
 * @brief A file's text.
 * @param path The file.
 * @return What it holds; empty for none.
 */
std::string FileText(const std::filesystem::path &path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

/**
 * @brief A file is put in an image's place only while no drive holds the
 *        image, neither one the NeXT runs with nor one it starts with next,
 *        and the outcome waits for the asker to take it.
 *
 * The files live in a folder of their own under the system's temporary
 * folder, removed at the end.
 */
void TestPlacementWaitsUntilNoDriveHoldsTheImage() {
  const std::filesystem::path folder = std::filesystem::temp_directory_path() / ("prvsly-requests-test-place-" + std::to_string(::getpid()));
  std::filesystem::create_directories(folder);
  const std::string from = (folder / "nextstep.dd.new").string();
  const std::string to = (folder / "nextstep.dd").string();
  WriteFile(from, "the copy");
  WriteFile(to, "the disk");
  prvsly::test::Check(prvsly_next_take_place_outcome() == PRVSLY_PLACE_NONE && prvsly_next_request_place(nullptr, to.c_str(), to.c_str()) == 0, kName,
                      "no placement is asked at the start, and one with a null path is dropped");
  MODISK &optical = ConfigureParams.MO.drive[1];
  optical.bDiskInserted = true;
  prvsly::CopyText(to.c_str(), optical.szImageName);
  prvsly::test::Check(prvsly_next_request_place(from.c_str(), to.c_str(), to.c_str()) == 1 && prvsly_next_request_place(from.c_str(), to.c_str(), to.c_str()) == 0 &&
                          prvsly_next_take_place_outcome() == PRVSLY_PLACE_WAITS,
                      kName, "only one placement waits, and it waits for the emulator");
  prvsly::test::Check(prvsly_next_pending_requests() == 0, kName, "a placement does not close a menu");
  prvsly::machine::HandleRequests();
  prvsly::test::Check(prvsly_next_request_place(from.c_str(), to.c_str(), to.c_str()) == 0 && prvsly_next_take_place_outcome() == PRVSLY_PLACE_HELD &&
                          prvsly_next_take_place_outcome() == PRVSLY_PLACE_NONE && FileText(to) == "the disk" && FileText(from) == "the copy",
                      kName, "an image a running drive holds is not written over, and the outcome is taken once");
  optical.bDiskInserted = false;
  s_Held = true;
  s_HeldParams.Floppy.drive[0].bDiskInserted = true;
  prvsly::CopyText(to.c_str(), s_HeldParams.Floppy.drive[0].szImageName);
  static_cast<void>(prvsly_next_request_place(from.c_str(), to.c_str(), to.c_str()));
  prvsly::machine::HandlePlacement();
  prvsly::test::Check(prvsly_next_take_place_outcome() == PRVSLY_PLACE_HELD && FileText(to) == "the disk", kName,
                      "nor is one a drive holds in the settings of the next start");
  s_HeldParams.Floppy.drive[0].bDiskInserted = false;
  static_cast<void>(prvsly_next_request_place(from.c_str(), to.c_str(), to.c_str()));
  prvsly::machine::HandlePlacement();
  prvsly::test::Check(prvsly_next_take_place_outcome() == PRVSLY_PLACE_DONE && FileText(to) == "the copy" && !std::filesystem::exists(from), kName,
                      "with no drive holding it, the file takes the image's place");
  static_cast<void>(prvsly_next_request_place(from.c_str(), to.c_str(), to.c_str()));
  prvsly::machine::HandlePlacement();
  prvsly::test::Check(prvsly_next_take_place_outcome() == PRVSLY_PLACE_FAILED, kName, "a file that is not there is a failed placement");
  prvsly::test::Check(s_LastLog == "a file is not put in place, because it cannot be renamed: " + from + ", errno " + std::to_string(ENOENT), kName,
                      "the log names the file that could not be renamed and the C library's error");
  s_Held = false;
  std::filesystem::remove_all(folder);
}

/**
 * @brief The image path of a drive request across threads.
 * @param number The request's number, from `0` to `kDrivesAcrossThreads` less one.
 * @return The number and a slash, `kPathRepeats` times.
 */
std::string PathOf(unsigned number) {
  std::string path;
  for (unsigned repeat = 0; repeat < kPathRepeats; ++repeat) {
    path += std::to_string(number);
    path += '/';
  }
  return path;
}

/**
 * @brief Posts drive and restart requests on one thread, as the admin, while
 *        another thread, as the emulator, takes them up.
 *
 * Every drive request has to arrive whole and in order, every restart has to
 * be taken up, and nothing may stay pending. The ThreadSanitizer build of
 * this test (`requests_threads_test`) reports any data race between the two.
 */
void TestRequestsAcrossThreads() {
  s_Running = false;
  s_Closes = 0;
  const unsigned starts = s_Starts;
  bool every_drive_whole = true;
  std::thread emulator([&every_drive_whole] {
    unsigned taken = 0;
    while (taken < kDrivesAcrossThreads) {
      prvsly::machine::HandleRequests();
      if (s_Closes == taken) {
        continue;
      }
      const prvsly::machine::DriveSettings &disk = s_Chosen.drives.at(0);
      every_drive_whole = every_drive_whole && s_Closes == taken + 1 && disk.image.View() == PathOf(taken) &&
                          disk.write_protected == (taken % kProtectedEvery != 0);
      taken = s_Closes;
    }
  });
  for (unsigned number = 0; number < kDrivesAcrossThreads; ++number) {
    if (number % kRestartEvery == 0) {
      prvsly_next_request_restart();
    }
    const std::string path = PathOf(number);
    while (prvsly_next_request_drive(0, PRVSLY_DRIVE_HARD_DISK, path.c_str(), static_cast<int>(number % kProtectedEvery)) == 0) {
      // The admin reads what is pending while it waits, as its run state does.
      static_cast<void>(prvsly_next_pending_requests());
    }
  }
  emulator.join();
  const unsigned restarts = s_Starts - starts;
  prvsly::test::Check(every_drive_whole && s_Closes == kDrivesAcrossThreads, kName,
                      "drive requests posted on another thread arrive whole and in order");
  prvsly::test::Check(restarts > 0 && restarts <= kDrivesAcrossThreads / kRestartEvery && prvsly_next_pending_requests() == 0, kName,
                      "restarts asked on another thread are taken up, and nothing stays pending");
}

}  // namespace

CNF_PARAMS ConfigureParams{};

namespace prvsly::machine {

bool NextRuns() { return s_Running; }
/** @brief The run as published: running as `s_Running` says, every other part as at the start. @return The run. */
NextRun LatestRun() { return {.progress = {.running = s_Running}}; }
bool PowerPanelShown() { return s_Panel; }
void HoldFileSettings() { ++s_FileHolds; }
NextSettings ReadNextSettings() { return s_Settings; }
void CloseWithSettings(const NextSettings &chosen, const NextSettings &shown, AfterSettings after) {
  ++s_Closes;
  s_Chosen = chosen;
  s_Shown = shown;
  s_After = after;
  s_Settings = chosen;
}
CNF_PARAMS &NextStartSettings() { return s_Held ? s_HeldParams : ConfigureParams; }
BlankOutcome MakeBlankDisk(const next::BlankDisk &blank, std::span<char> path, BlankProgress, void *) {
  ++s_BlankCalls;
  s_BlankBytes = blank.bytes;
  prvsly::CopyText("/disks/blank1440.fd", path);
  return s_BlankOutcome;
}
bool WriteFilesOut() {
  ++s_SyncCalls;
  return s_SyncSucceeds;
}
void StartNext() { ++s_Starts; }
void SwitchOffNow() { s_Running = false; }

}  // namespace prvsly::machine

extern "C" {

double prvsly_time() { return s_Now; }
void prvsly_log(const char *line) {
  s_LastLog = line;
  s_Logged += line;
  s_Logged += '\n';
}
void prvsly_reboot() {
  NotePower(s_Reboots);
  s_RebootWithoutKeep = s_RebootWithoutKeep || s_SessionKeeps != s_KeepsAtLastPower + 1;
  s_KeepsAtLastPower = s_SessionKeeps;
}
void prvsly_power_off() {
  NotePower(s_PowerOffs);
  s_PowerOffWithKeep = s_PowerOffWithKeep || s_SessionKeeps != s_KeepsAtLastPower;
  s_KeepsAtLastPower = s_SessionKeeps;
}
int prvsly_admin_keep_sessions() {
  ++s_SessionKeeps;
  return s_KeepAnswer;
}
int prvsly_admin_reset_starts() {
  ++s_StartResets;
  return s_StartResetAnswer;
}
void prvsly_next_press_power_key() { ++s_PowerKeys; }
void prvsly_next_tap_key(int usage) { s_Keys.push_back(usage); }

}  // extern "C"

int main() {
  TestSettingsWaitForTheirPanelAndShutdown();
  TestPhysicalPowerLeavesThePanelForThePerson();
  TestRequestedRestartAnswersAndWaits();
  TestOtherRequestsKeepTheirOrder();
  TestDriveConnectionAndEject();
  TestBlankFloppy();
  TestPowerWithoutARunningNext();
  TestLapsedPowerRequests();
  TestKioskAnswersOnlyThePanelPresentAtTheTick();
  TestKioskPowerKeyWaitsForTheTick();
  TestDimensionGoesThroughTheSettingsPath();
  TestFileSettingsStartAsTheMenusDo();
  TestPowerWaitsForTheFilesToSynchronize();
  TestEveryPiPowerResetsTheStartsFirst();
  TestPowerUnderWayIsAnnounced();
  TestOnlyARestartKeepsTheSessions();
  TestPlacementWaitsUntilNoDriveHoldsTheImage();
  TestRequestsAcrossThreads();
  return prvsly::test::Finish();
}
