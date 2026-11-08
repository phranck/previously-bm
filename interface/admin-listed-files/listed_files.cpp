/**
 * @file listed_files.cpp
 * @brief The files an owner may download and upload: see `listed_files.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-listed-files/listed_files.hpp"

#include "core/settings/settings_table.hpp"
#include "interface/admin-frame/request.hpp"
#include "interface/admin-machine/machine_store.hpp"

namespace prvsly::admin {

const std::array<ListedFileEntry, kListedFileCount> &ListedFiles() {
  static constexpr std::array<ListedFileEntry, kListedFileCount> kList{{
      {.file = ListedFile::kSettings, .name = kEntrySettings, .uploads = true, .upload_bytes_max = kSettingsFileBytesMax},
      {.file = ListedFile::kEmulatorConfig, .name = kEntryEmulatorConfig, .uploads = true, .upload_bytes_max = kStoredBytesMax},
      {.file = ListedFile::kSavedMachines, .name = kEntrySavedMachines, .uploads = true, .upload_bytes_max = kStoredBytesMax},
      {.file = ListedFile::kWifi, .name = kEntryWifi, .uploads = true, .upload_bytes_max = kBodyBytesMax},
      {.file = ListedFile::kDimensionRom, .name = kEntryDimensionRom, .uploads = true, .upload_bytes_max = kDimensionRomBytes},
      // The kernel keeps the log open to append to it, so it takes no upload.
      {.file = ListedFile::kLog, .name = kEntryLog, .uploads = false, .upload_bytes_max = 0},
      // The kernel moved this file aside and does not write it again, but it is a log like the one above, so it takes no upload either.
      {.file = ListedFile::kOlderLog, .name = kEntryLogOlder, .uploads = false, .upload_bytes_max = 0},
  }};
  return kList;
}

std::optional<ListedFileEntry> ListedFileAt(std::string_view path) {
  if (!path.starts_with(kListedFileRoutePrefix)) {
    return std::nullopt;
  }
  const std::string_view name = path.substr(kListedFileRoutePrefix.size());
  for (const ListedFileEntry &entry : ListedFiles()) {
    if (entry.name == name) {
      return entry;
    }
  }
  return std::nullopt;
}

}  // namespace prvsly::admin
