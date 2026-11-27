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

namespace {

/// The list, in the order of `ListedFile`, with the ceilings `ListedFiles()` names.
constexpr std::array<ListedFileEntry, kListedFileCount> kList{{
    {.file = ListedFile::kSettings, .name = kEntrySettings, .replaced = true, .uploads = true, .upload_bytes_max = kSettingsFileBytesMax},
    {.file = ListedFile::kEmulatorConfig, .name = kEntryEmulatorConfig, .replaced = true, .uploads = true, .upload_bytes_max = kStoredBytesMax},
    {.file = ListedFile::kSavedMachines, .name = kEntrySavedMachines, .replaced = true, .uploads = true, .upload_bytes_max = kStoredBytesMax},
    {.file = ListedFile::kWifi, .name = kEntryWifi, .replaced = true, .uploads = true, .upload_bytes_max = kBodyBytesMax},
    // The ROM is larger than a request's body may be, so `POST /api/dimension-rom` replaces it with the kernel's pinned image and it takes no upload.
    {.file = ListedFile::kDimensionRom, .name = kEntryDimensionRom, .replaced = true, .uploads = false, .upload_bytes_max = 0},
    // The kernel keeps the log open to append to it, so it takes no upload.
    {.file = ListedFile::kLog, .name = kEntryLog, .replaced = false, .uploads = false, .upload_bytes_max = 0},
    // The kernel moved this file aside and does not write it again, but it is a log like the one above, so it takes no upload either.
    {.file = ListedFile::kOlderLog, .name = kEntryLogOlder, .replaced = false, .uploads = false, .upload_bytes_max = 0},
}};

/**
 * @brief Whether every entry that takes an upload is one the admin replaces and has a ceiling a request's body can reach.
 * @return `true` if so; the build stops otherwise, as an upload above `kBodyBytesMax` is refused by the frame before the route sees it.
 */
consteval bool UploadsFitARequest() {
  for (const ListedFileEntry &entry : kList) {
    if (entry.uploads && (!entry.replaced || entry.upload_bytes_max > kBodyBytesMax)) {
      return false;
    }
  }
  return true;
}

static_assert(UploadsFitARequest(), "an entry takes an upload larger than a request's body, or one the admin does not count as replacing");

}  // namespace

const std::array<ListedFileEntry, kListedFileCount> &ListedFiles() { return kList; }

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
