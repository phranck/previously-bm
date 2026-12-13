/**
 * @file pi_test_machine.cpp
 * @brief The Pi as the test loop drives it: see `pi_test_machine.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin-test/pi_test_machine.hpp"

#include "boards/raspberry-pi/circle/pi_cores.hpp"
#include "boards/raspberry-pi/circle/task_sleep.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "boards/raspberry-pi/log/log_device.hpp"
#include "boards/raspberry-pi/log/log_hold.hpp"
#include "boards/raspberry-pi/profiler/sampler.hpp"
#include "boards/raspberry-pi/storage/card.hpp"
#include "boards/raspberry-pi/storage/card_hold.hpp"
#include "boards/raspberry-pi/storage/replaced_file.hpp"
#include "core/concurrency/turn.hpp"
#include "core/profiler/recording.hpp"
#include "core/settings/first_start_files.hpp"
#include "core/settings/settings.h"
#include "core/storage/shared_files.hpp"
#include "host/profiler.hpp"
#include "host/system.h"
#include "interface/admin-kernel/prefix_switch.hpp"
#include "interface/test-api/testapi.hpp"

#include <circle/sched/scheduler.h>

#include <span>

namespace prvsly {

namespace {

/// HTTP's Service Unavailable: `503`, the answer when the card cannot remove the Wi-Fi file or the admin password, write the firmware settings, or write or remove a file of a card's first start.
constexpr int kHttpUnavailable = 503;
/// The refusal's reason when the card cannot remove the Wi-Fi file.
constexpr std::string_view kWifiNotRemoved = "test.wifi-not-removed\n";
/// The refusal's reason when the card cannot remove one of the admin password file's names.
constexpr std::string_view kPasswordNotRemoved = "test.password-not-removed\n";
/// The refusal's reason when the card cannot write new firmware settings, and the old file stays.
constexpr std::string_view kFirmwareConfigNotWritten = "test.firmware-config-not-written\n";
/// The refusal's reason when the card cannot write a file of a card's first start, and the old file stays.
constexpr std::string_view kFirstStartFileNotWritten = "test.first-start-file-not-written\n";
/// The refusal's reason when the card cannot remove one of the names of a file of a card's first start.
constexpr std::string_view kFirstStartFileNotRemoved = "test.first-start-file-not-removed\n";

/// The name the lines of a recording's start and stop carry in the log: `"profile"`, which Circle's logger writes before the line and `": "`.
constexpr const char *kProfileLogSource = "profile";
/// The name the line of a kept start counter carries in the log: `"test"`, which Circle's logger writes before the line and `": "`.
constexpr const char *kTestLogSource = "test";
/// The digits after the point of the seconds a stop logs: `3`, down to a millisecond, as the stop's answer has them.
constexpr unsigned kLoggedSecondsDecimals = 3;
/// The bytes of a word of a record: `4`.
constexpr std::uint64_t kWordBytes = sizeof(std::uint32_t);

/// What the reading of a system's disk calls after each read: lets Circle's other tasks run between two reads of an ask.
void YieldToTasks() { CScheduler::Get()->Yield(); }

static_assert(kPiCores <= profiler::kCoresMax, "a recording names every core of the Pi");
static_assert(profiler::kMarkNames.size() <= profiler::kMarksMax, "a recording names every mark");

/**
 * @brief What the stopped recording's header says of each core; the admin's task, while no recording runs.
 * @return The figures of `profiler::Figures()`, core 0's first.
 */
std::array<profiler::CoreFigures, kPiCores> FiguresOfEveryCore() {
  std::array<profiler::CoreFigures, kPiCores> figures{};
  std::size_t core = 0;
  for (profiler::CoreFigures &of_core : figures) {
    of_core = profiler::Figures(core);
    ++core;
  }
  return figures;
}

}  // namespace

TestApiScreenshot PiTestMachine::Screen() { return TestApiTakeScreen(TheScreenCapture(), SleepAsATask); }

TestApiScreenshot PiTestMachine::CubeScreen() { return TestApiTakeScreen(TheCubeCapture(), SleepAsATask); }

TestApiReply PiTestMachine::Key(std::string_view query) { return TestApiKey(query); }

TestApiReply PiTestMachine::Mouse(std::string_view query) { return TestApiMouse(query); }

TestApiReply PiTestMachine::Card(std::string_view query) { return TestApiCard(query); }

TestApiReply PiTestMachine::RemoveWifi() {
  card::Result removed = card::Result::Ok;
  {
    // The Cockpit writes the file in place, holding the turn the whole time.
    const Turn turn = Turn::Take(SharedFilesTurn());
    removed = card::Remove(PRVSLY_WIFI_CONFIG_PATH);
  }
  if (removed == card::Result::Ok || removed == card::Result::NotFound) {
    return {};
  }
  return {.status = kHttpUnavailable, .text = kWifiNotRemoved};
}

TestApiReply PiTestMachine::RemovePassword() {
  if (card::RemoveReplaced(m_PasswordPath)) {
    return {};
  }
  return {.status = kHttpUnavailable, .text = kPasswordNotRemoved};
}

admin::DiscRemoval PiTestMachine::RemoveDisc(std::string_view name) { return m_pDiscs->Remove(name); }

admin::DiskFileRemoval PiTestMachine::RemoveSystem(const admin::KnownSystem &system) { return admin::RemoveSystemDisk(*m_pDisks, system); }

admin::SystemDigest PiTestMachine::DigestSystem(const admin::KnownSystem &system, std::uint64_t from) { return m_Digester.Ask(*m_pDisks, system, from, YieldToTasks); }

admin::DiskFileRemoval PiTestMachine::RemoveBackup(std::string_view name) { return admin::RemoveBackupCopy(*m_pDisks, name); }

admin::TestDiskMaking PiTestMachine::MakeDisk(const admin::KnownSystem &system) { return admin::MakeTestDisk(*m_pDisks, system, m_Scratch); }

std::optional<std::string_view> PiTestMachine::ClaimCode() {
  const std::size_t length = m_ClaimCode(m_ShownCode);
  if (length == 0) {
    return std::nullopt;
  }
  return std::string_view{m_ShownCode.data(), length};
}

unsigned PiTestMachine::KeepStartsAtNextRestart() {
  const unsigned starts = m_KeepStarts();
  LogLine(kTestLogSource, LogNotice) << "The next restart keeps the count of starts at " << starts;
  return starts;
}

admin::OpenedBody PiTestMachine::OpenCardFile(std::string_view path) {
  Bodies::Lease *lease = m_Bodies.Take();
  if (lease == nullptr) {
    return {.body = nullptr, .outcome = admin::BodyOpen::kBusy};
  }
  if (!lease->Held().Open(path)) {
    lease->Release();  // no answer holds it, so the next request may take it
    return {.body = nullptr, .outcome = admin::BodyOpen::kAbsent};
  }
  return {.body = lease, .outcome = admin::BodyOpen::kOpened};
}

admin::OpenedBody PiTestMachine::OpenLog() { return OpenCardFile(kLogFilePath); }

admin::OpenedBody PiTestMachine::OpenFirmwareConfig() { return OpenCardFile(admin::kConfigPath); }

TestApiReply PiTestMachine::ReplaceFirmwareConfig(std::string_view text) {
  if (card::WriteReplaced(admin::kConfigPath, text)) {
    return {};
  }
  return {.status = kHttpUnavailable, .text = kFirmwareConfigNotWritten};
}

admin::OpenedBody PiTestMachine::OpenFirstStartFile(FirstStartFile file) { return OpenCardFile(FirstStartFilePath(file)); }

TestApiReply PiTestMachine::ReplaceFirstStartFile(FirstStartFile file, std::string_view text) {
  if (card::WriteReplaced(FirstStartFilePath(file), text)) {
    return {};
  }
  return {.status = kHttpUnavailable, .text = kFirstStartFileNotWritten};
}

TestApiReply PiTestMachine::RemoveFirstStartFile(FirstStartFile file) {
  if (card::RemoveReplaced(FirstStartFilePath(file))) {
    return {};
  }
  return {.status = kHttpUnavailable, .text = kFirstStartFileNotRemoved};
}

admin::ProfileStart PiTestMachine::StartProfile(std::uint32_t period_us) {
  switch (profiler::Start(period_us)) {
    case profiler::StartResult::Started:
      LogLine(kProfileLogSource, LogNotice) << "Recording started, each core samples itself every " << period_us << " us";
      return admin::ProfileStart::kStarted;
    case profiler::StartResult::Recording:
      return admin::ProfileStart::kRecording;
    case profiler::StartResult::BadPeriod:
      return admin::ProfileStart::kBadPeriod;
    case profiler::StartResult::NoMemory:
      return admin::ProfileStart::kNoMemory;
    case profiler::StartResult::CoreSilent:
      break;
  }
  return admin::ProfileStart::kCoreSilent;
}

admin::ProfileStopped PiTestMachine::StopProfile() {
  switch (profiler::Stop()) {
    case profiler::StopResult::Stopped:
      break;
    case profiler::StopResult::NotRecording:
      return {.outcome = admin::ProfileStop::kNotRecording};
    case profiler::StopResult::CoreSilent:
      return {.outcome = admin::ProfileStop::kCoreSilent};
  }
  admin::ProfileStopped stopped{.outcome = admin::ProfileStop::kStopped,
                                .period_us = profiler::PeriodUs(),
                                .seconds_held = static_cast<double>(profiler::HeldTicks()) / static_cast<double>(profiler::ClockHz()),
                                .core_count = kPiCores};
  const std::array<profiler::CoreFigures, kPiCores> figures = FiguresOfEveryCore();
  std::uint64_t words_held = 0;
  std::size_t core = 0;
  for (const profiler::CoreFigures &of_core : figures) {
    stopped.cores.at(core) = {.bytes_written = of_core.words_written * kWordBytes, .records_overwritten = of_core.records_overwritten};
    ++core;
    words_held += of_core.words_held;
  }
  stopped.bytes = profiler::HeaderBytes(kPiCores, profiler::kMarkNames.size()) + words_held * kWordBytes;
  LogLine(kProfileLogSource, LogNotice) << "Recording stopped, it holds " << Fixed{stopped.seconds_held, kLoggedSecondsDecimals} << " s in " << stopped.bytes << " bytes";
  return stopped;
}

admin::ProfileOpen PiTestMachine::OpenProfile(profiler::RecordingBytes &recording) {
  switch (profiler::Now()) {
    case profiler::State::Stopped:
      break;
    case profiler::State::Recording:
      return admin::ProfileOpen::kRecording;
    case profiler::State::None:
      return admin::ProfileOpen::kNone;
  }
  const std::array<profiler::CoreFigures, kPiCores> figures = FiguresOfEveryCore();
  std::array<profiler::HeldRuns, kPiCores> runs{};
  std::size_t core = 0;
  for (profiler::HeldRuns &of_core : runs) {
    of_core = profiler::Held(core);
    ++core;
  }
  const profiler::Header header{.commit = PRVSLY_COMMIT,
                                .board = prvsly_board_name(),
                                .clock_hz = profiler::ClockHz(),
                                .period_us = profiler::PeriodUs(),
                                .cores = figures,
                                .marks = profiler::kMarkNames};
  // The asserts beside `kWordBytes` and the rings themselves make this a recording a header describes, so it is taken.
  return recording.Assign(header, runs) ? admin::ProfileOpen::kOpened : admin::ProfileOpen::kNone;
}

bool PiTestMachine::HoldCard(std::uint32_t ms) { return card::RequestHold(ms); }

bool PiTestMachine::HoldLog(std::uint32_t ms) {
  if (!log_hold::Request(ms)) {
    return false;
  }
  // The core that writes the log file takes the hold as it writes the next piece of the queue, so a line is queued after the request.
  LogLine(kTestLogSource, LogNotice) << "The log's writer waits " << ms << " ms before its next piece";
  return true;
}

void PiTestMachine::HoldAdmin(std::uint32_t ms) {
  LogLine(kTestLogSource, LogNotice) << "The admin holds its task for " << ms << " ms";
  m_SleepTask(ms);
}

}  // namespace prvsly
