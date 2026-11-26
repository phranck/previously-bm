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
#include "core/next/next_folder.hpp"
#include "core/settings/settings.h"
#include "core/text/text_line.hpp"

#include <array>
#include <cstddef>
#include <string_view>

namespace prvsly {

namespace {

/// What every path of the list begins with: `"/"`, the card's root, so no path leads anywhere else. A download names a file by the part of its path after the last folder (`next::FileNameOf()`).
constexpr std::string_view kRootFolder = "/";

/// The settings file: `"/previously.cfg"`, `PRVSLY_SETTINGS_FILE` in the card's root, where the kernel loads it (`kSettingsFile` in `boards/raspberry-pi/kernel/pi_kernel.cpp`).
constexpr std::string_view kSettingsPath = "/" PRVSLY_SETTINGS_FILE;

/// What the name of every kernel the firmware starts ends in: `".img"`, as `previously-pi4.img` and `previously-pi5.img` in `card/config.txt`. No file of the list does.
constexpr std::string_view kKernelSuffix = ".img";

/// The path of each file of the list, in the order of `admin::ListedFile`.
constexpr std::array<std::string_view, admin::kListedFileCount> kPaths{
    kSettingsPath,              // `kSettings`
    kCardEmulatorConfigPath,    // `kEmulatorConfig`
    kCardSavedMachinesPath,     // `kSavedMachines`
    PRVSLY_WIFI_CONFIG_PATH,    // `kWifi`
    admin::kDimensionRomPath,   // `kDimensionRom`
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

/**
 * @brief Opens the file of the list a download reads.
 *
 * A file the admin replaces (`admin::ListedFileEntry::replaced`) is read in
 * `card::ReadReplaced()`'s precedence, so a streamed answer never uses a new
 * file early: its backup is the old file until the replacement has removed
 * it, then the file itself, then the new file. A file the admin never
 * replaces has neither, so only its own path is read. That matters for the
 * log, whose backup name, `/previously.log.old`, is the older log
 * (`kOlderLogFilePath`), which the backup precedence would serve in place of
 * the running log.
 *
 * @param body The body to open the file in.
 * @param file Which file.
 * @return `true` if one of the file's names opened in @p body.
 */
bool OpenForDownload(CardFileBody &body, admin::ListedFile file) {
  const std::string_view path = PathOf(file);
  if (!admin::ListedFiles().at(static_cast<std::size_t>(file)).replaced) {
    return body.Open(path);
  }
  const TextLine backup_path = card::BackupFilePath(path);
  const TextLine new_path = card::NewFilePath(path);
  return (!backup_path.View().empty() && body.Open(backup_path.View())) || body.Open(path) ||
         (!new_path.View().empty() && body.Open(new_path.View()));
}

}  // namespace

admin::ListedFileBody CardListedFileStore::Open(admin::ListedFile file) {
  const std::string_view path = PathOf(file);
  const std::string_view name = next::FileNameOf(path);
  Bodies::Lease *lease = m_Bodies.Take();
  if (lease == nullptr) {
    return {.opened = {.body = nullptr, .outcome = admin::BodyOpen::kBusy}, .file_name = name};
  }
  if (OpenForDownload(lease->Held(), file)) {
    return {.opened = {.body = lease, .outcome = admin::BodyOpen::kOpened}, .file_name = name};
  }
  lease->Release();  // no answer holds it, so the next request may take it
  return {.opened = {.body = nullptr, .outcome = admin::BodyOpen::kAbsent}, .file_name = name};
}

bool CardListedFileStore::Replace(admin::ListedFile file, std::span<const char> bytes) { return card::WriteReplaced(PathOf(file), bytes); }

}  // namespace prvsly
