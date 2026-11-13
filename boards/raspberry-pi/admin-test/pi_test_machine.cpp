/**
 * @file pi_test_machine.cpp
 * @brief The Pi as the test loop drives it: see `pi_test_machine.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin-test/pi_test_machine.hpp"

#include "boards/raspberry-pi/circle/task_sleep.hpp"
#include "boards/raspberry-pi/log/log_device.hpp"
#include "boards/raspberry-pi/storage/card.hpp"
#include "core/settings/settings.h"
#include "interface/test-api/testapi.hpp"

namespace prvsly {

namespace {

/// HTTP's Service Unavailable: `503`, the answer when the card cannot remove the Wi-Fi file.
constexpr int kHttpUnavailable = 503;
/// The refusal's reason when the card cannot remove the Wi-Fi file.
constexpr std::string_view kWifiNotRemoved = "test.wifi-not-removed\n";

}  // namespace

TestApiScreenshot PiTestMachine::Screen() { return TestApiTakeScreen(SleepAsATask); }

TestApiReply PiTestMachine::Key(std::string_view query) { return TestApiKey(query); }

TestApiReply PiTestMachine::Mouse(std::string_view query) { return TestApiMouse(query); }

TestApiReply PiTestMachine::Card(std::string_view query) { return TestApiCard(query); }

TestApiReply PiTestMachine::RemoveWifi() {
  const card::Result removed = card::Remove(PRVSLY_WIFI_CONFIG_PATH);
  if (removed == card::Result::Ok || removed == card::Result::NotFound) {
    return {};
  }
  return {.status = kHttpUnavailable, .text = kWifiNotRemoved};
}

std::optional<std::string_view> PiTestMachine::ClaimCode() {
  const std::size_t length = m_ClaimCode(m_ShownCode);
  if (length == 0) {
    return std::nullopt;
  }
  return std::string_view{m_ShownCode.data(), length};
}

admin::OpenedBody PiTestMachine::OpenLog() {
  Bodies::Lease *lease = m_Logs.Take();
  if (lease == nullptr) {
    return {.body = nullptr, .outcome = admin::BodyOpen::kBusy};
  }
  if (!lease->Held().Open(kLogFilePath)) {
    lease->Release();  // no answer holds it, so the next request may take it
    return {.body = nullptr, .outcome = admin::BodyOpen::kAbsent};
  }
  return {.body = lease, .outcome = admin::BodyOpen::kOpened};
}

}  // namespace prvsly
