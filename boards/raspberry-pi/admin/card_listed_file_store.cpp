/**
 * @file card_listed_file_store.cpp
 * @brief The files of the admin's list on the card: see `card_listed_file_store.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/card_listed_file_store.hpp"

#include "boards/raspberry-pi/admin-machine/card_machine_store.hpp"
#include "boards/raspberry-pi/admin/card_password_file.hpp"
#include "boards/raspberry-pi/log/paths.hpp"
#include "boards/raspberry-pi/storage/replaced_file.hpp"
#include "core/settings/settings.h"
#include "core/text/text_line.hpp"

#include <array>
#include <cstddef>
#include <string_view>

namespace prvsly {

namespace {

/// The folder every file of the list is in: `"/"`, the card's root; a download names a file by its path after it.
constexpr std::string_view kRootFolder = "/";

/// The settings file: `"/previously.cfg"`, `PRVSLY_SETTINGS_FILE` in the card's root, where the kernel loads it (`kSettingsFile` in `boards/raspberry-pi/kernel/pi_kernel.cpp`).
constexpr std::string_view kSettingsPath = "/" PRVSLY_SETTINGS_FILE;

/// What the name of every kernel the firmware starts ends in: `".img"`, as `previously-pi4.img` and `previously-pi5.img` in `sdcard/config.txt`. No file of the list does.
constexpr std::string_view kKernelSuffix = ".img";

/// The path of each file of the list, in the order of `admin::ListedFile`.
constexpr std::array<std::string_view, admin::kListedFileCount> kPaths{
    kSettingsPath,              // `kSettings`
    kCardEmulatorConfigPath,    // `kEmulatorConfig`
    kCardSavedMachinesPath,     // `kSavedMachines`
    PRVSLY_WIFI_CONFIG_PATH,    // `kWifi`
    "/roms/ND_step1_v43.BIN",  // `kDimensionRom`
    kLogFilePath,               // `kLog`
    kOlderLogFilePath,          // `kOlderLog`
};

/**
 * @brief Whether every path of the list lies in the root and is neither the password file nor a kernel.
 * @return `true` if so; the build stops otherwise.
 */
consteval bool PathsAreAllowed() {
  for (const std::string_view path : kPaths) {
    if (!path.starts_with(kRootFolder) || path == kCardPasswordPath || path.ends_with(kKernelSuffix)) {
      return false;
    }
  }
  return true;
}

static_assert(PathsAreAllowed(), "the list holds a path outside the root, the password file or a kernel");

/**
 * @brief The path of a file of the list.
 * @param file Which file.
 * @return Its path from the card's root.
 */
std::string_view PathOf(admin::ListedFile file) { return kPaths.at(static_cast<std::size_t>(file)); }

}  // namespace

admin::ListedFileBody CardListedFileStore::Open(admin::ListedFile file) {
  const std::string_view path = PathOf(file);
  const std::string_view name = path.substr(kRootFolder.size());
  Bodies::Lease *lease = m_Bodies.Take();
  if (lease == nullptr) {
    return {.opened = {.body = nullptr, .outcome = admin::BodyOpen::kBusy}, .file_name = name};
  }
  CardFileBody &body = lease->Held();
  // A backup is the old file until the replacement has removed it. The same
  // precedence as ReadReplaced() keeps a streamed answer from using the new file early.
  const TextLine backup_path = card::BackupFilePath(path);
  const TextLine new_path = card::NewFilePath(path);
  if ((!backup_path.View().empty() && body.Open(backup_path.View())) || body.Open(path) ||
      (!new_path.View().empty() && body.Open(new_path.View()))) {
    return {.opened = {.body = lease, .outcome = admin::BodyOpen::kOpened}, .file_name = name};
  }
  lease->Release();  // no answer holds it, so the next request may take it
  return {.opened = {.body = nullptr, .outcome = admin::BodyOpen::kAbsent}, .file_name = name};
}

bool CardListedFileStore::Replace(admin::ListedFile file, std::span<const char> bytes) { return card::WriteReplaced(PathOf(file), bytes); }

}  // namespace prvsly
