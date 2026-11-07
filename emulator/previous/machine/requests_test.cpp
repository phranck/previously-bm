/**
 * @file requests_test.cpp
 * @brief Tests shutdown requests against a controlled screen and clock.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/machine_internal.hpp"
#include "emulator/previous/machine/next_machine.h"

#include "core/next/next_shutdown.hpp"
#include "core/testing/check.hpp"
#include "emulator/previous/input/next_input.h"
#include "host/clock.h"
#include "host/log.h"
#include "host/system.h"

#include <vector>
#include <string_view>

namespace {

constexpr const char *kName = "shutdown requests";
double s_Now = 0.0;
bool s_Running = true;
bool s_Panel = false;
unsigned s_PowerKeys = 0;
unsigned s_Reboots = 0;
unsigned s_PowerOffs = 0;
unsigned s_Starts = 0;
std::vector<int> s_Keys;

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
  prvsly_next_request_start_from(nullptr);
  prvsly::test::Check(prvsly_next_pending_requests() == 0, kName, "a null start path queues nothing");
  prvsly_next_request_start_from("first.img");
  prvsly_next_request_start_from("ignored.img");
  prvsly::test::Check(prvsly_next_pending_requests() != 0, kName, "a start from an image is pending");
  prvsly::machine::HandleRequests();
  prvsly::test::Check(std::string_view(ConfigureParams.SCSI.target[0].szImageName) == "first.img", kName,
                      "the first queued disk starts the NeXT");
  prvsly::test::Check(prvsly_next_request_drive(7, PRVSLY_DRIVE_HARD_DISK, "bad.img", 1) == 0 &&
                      prvsly_next_request_drive(0, 99, "bad.img", 1) == 0, kName, "invalid drives are refused");
  prvsly::test::Check(prvsly_next_request_drive(0, PRVSLY_DRIVE_HARD_DISK, nullptr, 1) == 1 &&
                      prvsly_next_request_drive(0, PRVSLY_DRIVE_CD_ROM, "ignored.iso", 0) == 0, kName,
                      "only one drive request waits");
  prvsly::test::Check(prvsly_next_pending_requests() != 0, kName, "a queued drive request is visible as pending");
  prvsly::machine::HandleRequests();
  prvsly::test::Check(prvsly_next_pending_requests() == 0, kName, "taking up the drive request clears its pending state");
  prvsly::test::Check(!ConfigureParams.SCSI.target[0].bDiskInserted && ConfigureParams.SCSI.target[0].bWriteProtected,
                      kName, "an empty protected drive is applied");
  static_cast<void>(prvsly_next_request_drive(0, PRVSLY_DRIVE_CD_ROM, "disc.iso", PRVSLY_DRIVE_KEEP_PROTECTION));
  prvsly::machine::HandleRequests();
  prvsly::test::Check(ConfigureParams.SCSI.target[0].bDiskInserted && ConfigureParams.SCSI.target[0].bWriteProtected,
                      kName, "a later disc keeps the drive's protection");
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

}  // namespace

CNF_PARAMS ConfigureParams{};

namespace prvsly::machine {

bool NextRuns() { return s_Running; }
bool PowerPanelShown() { return s_Panel; }
bool TakeHeldSettings() { return false; }
CNF_PARAMS &NextStartSettings() { return ConfigureParams; }
void NoteSettingsChanged() {}
void SaveSettingsIfChanged() {}
void WriteFilesOut() {}
void StartNext() { ++s_Starts; }
void SwitchOffNow() { s_Running = false; }

}  // namespace prvsly::machine

extern "C" {

double prvsly_time() { return s_Now; }
void prvsly_log(const char *) {}
void prvsly_reboot() { ++s_Reboots; }
void prvsly_power_off() { ++s_PowerOffs; }
void prvsly_next_press_power_key() { ++s_PowerKeys; }
void prvsly_next_tap_key(int usage) { s_Keys.push_back(usage); }
void prvsly_next_settings_begin() {}
void prvsly_next_settings_apply(int) {}

}  // extern "C"

int main() {
  TestSettingsWaitForTheirPanelAndShutdown();
  TestPhysicalPowerLeavesThePanelForThePerson();
  TestRequestedRestartAnswersAndWaits();
  TestOtherRequestsKeepTheirOrder();
  TestPowerWithoutARunningNext();
  TestLapsedPowerRequests();
  TestKioskAnswersOnlyThePanelPresentAtTheTick();
  return prvsly::test::Finish();
}
