/**
 * @file card_boot_trial.cpp
 * @brief Bind a release trial to the boot medium, EEPROM capabilities and running firmware.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */
#include "boards/raspberry-pi/admin/card_boot_trial.hpp"

#include "boards/raspberry-pi/admin/card_config_files.hpp"
#include "boards/raspberry-pi/admin/log_source.hpp"
#include "boards/raspberry-pi/admin/starts_file.hpp"
#include "boards/raspberry-pi/admin/trial_startup.hpp"
#include "boards/raspberry-pi/circle/clock.hpp"
#include "boards/raspberry-pi/circle/headers.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "boards/raspberry-pi/storage/card_devices.hpp"
#include "core/text/hex_text.hpp"

#include <circle/bcmpropertytags.h>

#include <circle/sched/scheduler.h>

#include <array>
#include <atomic>
#include <chrono>
#include <vector>

namespace prvsly {
namespace {
constexpr u32 kFirmwareHash = 0x00000003;   ///< RPI_FIRMWARE_GET_FIRMWARE_HASH.
constexpr u32 kSetRebootFlags = 0x00038064; ///< RPI_FIRMWARE_SET_REBOOT_FLAGS.
constexpr u32 kGetRebootFlags = 0x00030064; ///< RPI_FIRMWARE_GET_REBOOT_FLAGS.
constexpr u32 kTryboot = 1;                 ///< One-shot flag in the Raspberry Pi Linux firmware driver.
constexpr std::size_t kHashWords = 5;       ///< VideoCore reports a SHA-1 build ID as five host-order words.
/// True once the admin armed a firmware trial.
std::atomic<bool> s_trial{false};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): admin publishes once to the reset core

/// @brief Shared by the two cooperative tasks on core 0. @return This boot's launch decision.
TrialStartup &Startup() {
  static TrialStartup startup;
  return startup;
}

/// @brief Recognize a managed trial even if its command line was lost. @return True only on a one-shot boot.
bool ManagedTrial() {
  if (card::BootloaderWord("tryboot") != 1) {
    return false;
  }
  if (CKernelOptions::Get()->GetAppOptionString("pvtrial") != nullptr) {
    return true;
  }
  CardConfigFiles files;
  std::vector<char> room(admin::kConfigBytesMax);
  const auto selector = files.ReadWhole("/tryboot.txt", room);
  return selector && selector->ends_with(admin::kTrialMarker) && !admin::BootFolder(*selector).empty();
}

/// @brief Read the reboot flags. @return No value for an unsupported or malformed response.
std::optional<u32> Flags() {
  CBcmPropertyTags tags;
  TPropertyTagSimple tag{};
  if (!tags.GetTag(kGetRebootFlags, &tag, sizeof tag, 0) || tag.Tag.nValueLength != sizeof tag.nValue) {
    return std::nullopt;
  }
  return static_cast<u32>(tag.nValue);
}

/// @brief Write reboot flags through the mailbox. @param value Flags. @return Whether the firmware acknowledged the request.
bool SetFlags(u32 value) {
  CBcmPropertyTags tags;
  TPropertyTagSimple tag{};
  tag.Tag.nTagId = kSetRebootFlags;
  tag.Tag.nValueBufSize = sizeof value;
  tag.Tag.nValueLength = sizeof value;
  tag.nValue = value;
  constexpr u32 response = 1U << 31U;
  return tags.GetTags(&tag, sizeof tag) && (tag.Tag.nValueLength & response) != 0;
}
}  // namespace

bool FirmwareTrialRequested() { return s_trial.load(); }

bool AwaitFirmwareTrial() {
  auto &startup = Startup();
  startup.Ready(ManagedTrial());
  // Match the test loop's restart window for acquiring a network and binding the listener.
  constexpr std::chrono::seconds listenerLimit{120};
  const auto deadline = ClockNow() + listenerLimit;
  while (startup.Waiting(ClockNow() >= deadline)) {
    CScheduler::Get()->Yield();
  }
  if (!startup.Launch()) {
    LogLine(kAdminLogSource, LogWarning) << "Firmware trial not accepted before guest startup. Restarting with previous boot set";
    CardStartsFile starts;
    if (!admin::ResetAdminStarts(starts)) {
      LogLine(kAdminLogSource, LogWarning) << "Cannot reset the count of starts";
    }
  }
  return startup.Launch();
}

bool CardBootTrial::Supported() {
  // A fallback mount may be another installation. USB enumeration alone does not identify a boot drive.
  const auto trial = card::BootloaderWord("tryboot");
  if (card::mounted_device != card::Device::SdCard || card::BootloaderWord("boot-mode") != card::kBootModeSdCard ||
      card::BootloaderWord("partition") != 1 || !trial || *trial > 1) {
    return false;
  }
#if RASPPI == 4
  // The December 2022 default EEPROM release includes long start_file and fixup_file support.
  constexpr std::uint32_t minimum = 1669852800;
  if (card::BootloaderWord("build-timestamp").value_or(0) < minimum || FirmwareHash().empty()) {
    return false;
  }
#endif
  return *trial == 1 || Flags() == 0;
}

std::string CardBootTrial::FirmwareHash() {
  struct FirmwareTag {
    TPropertyTag header{};                  ///< Mailbox header.
    std::array<u32, kHashWords> words{};     ///< Five words in display order.
  } tag;
  CBcmPropertyTags tags;
  if (!tags.GetTag(kFirmwareHash, &tag, sizeof tag, 0) || tag.header.nValueLength != sizeof tag.words) {
    return {};
  }
  std::array<std::uint8_t, sizeof tag.words> bytes{};
  std::size_t index = 0;
  constexpr unsigned bits = 8;
  for (const auto word : tag.words) {
    for (auto left = sizeof word; left > 0; --left) {
      bytes.at(index++) = static_cast<std::uint8_t>(word >> ((left - 1) * bits));
    }
  }
  std::string text(bytes.size() * kHexDigitsPerByte, '0');
  return WriteHex(bytes, text) ? text : std::string{};
}

std::optional<bool> CardBootTrial::Missing(std::string_view path) {
  const auto result = card::Stat(path, nullptr);
  if (result == card::Result::NotFound) {
    return true;
  }
  return result == card::Result::Ok ? std::optional<bool>{false} : std::nullopt;
}

bool CardBootTrial::Create(std::string_view path, bool directory) {
  return (directory ? card::CreateFolder(path) : m_file.Open(path, card::Mode::Create)) == card::Result::Ok;
}

bool CardBootTrial::Write(std::span<const char> bytes) { return m_file.Write(bytes) == card::Result::Ok; }

bool CardBootTrial::Close() { return !m_file.IsOpen() || m_file.Close() == card::Result::Ok; }

bool CardBootTrial::Move(std::string_view from, std::string_view to) { return card::Rename(from, to) == card::Result::Ok; }

bool CardBootTrial::Remove(std::string_view path) { return card::Remove(path) == card::Result::Ok; }

bool CardBootTrial::Select(std::string_view text) {
  CardConfigFiles config;
  return config.WriteAt(admin::kConfigPath, {.offset = 0, .bytes = text});
}

bool CardBootTrial::RequestTrial() {
  if (card::BootloaderWord("tryboot") != 0 || Flags() != 0) {
    return false;
  }
  if (!SetFlags(kTryboot) || Flags() != kTryboot) {
    static_cast<void>(SetFlags(0));
    return false;
  }
  s_trial.store(true);
  return true;
}

admin::TrialResult CardBootTrial::Started(admin::Platform &platform) {
  const std::string_view token{CKernelOptions::Get()->GetAppOptionString("pvtrial", "")};
  const bool trial = card::BootloaderWord("tryboot") == 1;
  auto &startup = Startup();
  while (trial && startup.Starting()) {
    CScheduler::Get()->Yield();
  }
  if (trial && !startup.BeginCheck()) {
    return admin::TrialResult::Ordinary;
  }
  const auto result = Confirm(token, platform.Version(), trial);
  if (result == admin::TrialResult::Promoted) {
    LogLine(kAdminLogSource, LogNotice) << "Firmware trial verified and selected. Previous boot set retained";
  } else if (result == admin::TrialResult::Repair) {
    LogLine(kAdminLogSource, LogError) << "Firmware trial failed to restore config.txt. Keep power on and recover previous.txt";
  } else if (result == admin::TrialResult::Reverted || !token.empty()) {
    LogLine(kAdminLogSource, LogWarning) << "Firmware trial not confirmed. Keeping the previous boot set";
  }
  if (trial) {
    startup.Finish(result);
    // Keep requests out while the kernel closes the log and restarts.
    while (!startup.Launch()) {
      CScheduler::Get()->Yield();
    }
  }
  return result;
}

}  // namespace prvsly
