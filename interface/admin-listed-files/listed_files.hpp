/**
 * @file listed_files.hpp
 * @brief The files on the card an owner may download from the admin and upload to it: a fixed list, and the route each entry has.
 *
 * A request names an entry of the list, never a path: `GET /api/file/<entry>`
 * downloads the entry's file and `POST /api/file/<entry>` replaces it. The
 * route is compared byte for byte with the list and is not decoded, so no
 * request reaches a file the list does not name. The list holds neither the
 * admin's password file nor a kernel. Which path each entry has on the card
 * is the board's (`ListedFileStore`), apart from the NeXTdimension ROM's,
 * `kDimensionRomPath`, which its metadata states as well. Pure, so
 * `listed_file_routes_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_LISTED_FILES_LISTED_FILES_HPP_
#define PRVSLY_INTERFACE_ADMIN_LISTED_FILES_LISTED_FILES_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace prvsly::admin {

/** @brief A file on the list. */
enum class ListedFile : std::uint8_t {
  kSettings,        ///< The Pi's settings file, `previously.cfg`; the default.
  kEmulatorConfig,  ///< The emulator's configuration, `previous.cfg`.
  kSavedMachines,   ///< The configurations the owner saved in the admin, `previously-machines.json`.
  kWifi,            ///< The Wi-Fi network's settings, `wpa_supplicant.conf`.
  kDimensionRom,    ///< The NeXTdimension ROM, `roms/ND_step1_v43.BIN`, which takes no upload: `POST /api/dimension-rom` installs it (`dimension_rom_routes.hpp`).
  kLog,             ///< The kernel's log file, `previously.log`, which takes no upload.
  kOlderLog,        ///< The log file the kernel moved aside at its size limit, `previously.log.old`, which takes no upload.
};

/** @brief An entry of the list: which file, the name a request gives it, whether the admin replaces it, and what an upload of it may be. */
struct ListedFileEntry {
  ListedFile file = ListedFile::kSettings;  ///< The file; `kSettings` by default.
  std::string_view name;                    ///< The entry's name after `kListedFileRoutePrefix`, lowercase letters and hyphens; empty by default, which no route has.
  bool replaced = false;                    ///< Whether the admin replaces the file (`ListedFileStore::Replace()`), by an upload or by a route of its own; `true` for every entry that `uploads`. A board's store reads a replaced file in the order a replacement leaves it (`card_listed_file_store.cpp`). `false` by default, for a file only the kernel writes.
  bool uploads = false;                     ///< Whether `POST` replaces the file with the request's body; `false` by default, and then `POST` has no route for it.
  std::size_t upload_bytes_max = 0;         ///< The largest body an upload may have, the most the file's readers read; an upload above it is `413`. `0` by default, for an entry that takes no upload.
};

/// What every route of the list begins with: `"/api/file/"`, followed by an entry's name.
inline constexpr std::string_view kListedFileRoutePrefix = "/api/file/";

/// The name of the settings file's entry: `"settings"`.
inline constexpr std::string_view kEntrySettings = "settings";

/// The name of the emulator's configuration's entry: `"emulator-config"`.
inline constexpr std::string_view kEntryEmulatorConfig = "emulator-config";

/// The name of the saved configurations' entry: `"saved-machines"`.
inline constexpr std::string_view kEntrySavedMachines = "saved-machines";

/// The name of the Wi-Fi settings' entry: `"wifi"`.
inline constexpr std::string_view kEntryWifi = "wifi";

/// The name of the NeXTdimension ROM's entry: `"dimension-rom"`.
inline constexpr std::string_view kEntryDimensionRom = "dimension-rom";

/// The NeXTdimension ROM's exact size: `131072` bytes, more than a request's body carries (`kBodyBytesMax`), which is why its entry takes no upload.
inline constexpr std::size_t kDimensionRomBytes = std::size_t{128} * 1024;

/// The NeXTdimension ROM's path from the card's root: `"/roms/ND_step1_v43.BIN"`, where the card's store keeps it (`card_listed_file_store.cpp`) and its metadata says it is (`dimension_rom_routes.cpp`). Its download names it by the part after the folder, `ND_step1_v43.BIN`.
inline constexpr std::string_view kDimensionRomPath = "/roms/ND_step1_v43.BIN";

/// The name of the log's entry: `"log"`.
inline constexpr std::string_view kEntryLog = "log";

/// The name of the older log's entry: `"log-older"`.
inline constexpr std::string_view kEntryLogOlder = "log-older";

/// How many entries the list has: `7`, one per value of `ListedFile`.
inline constexpr std::size_t kListedFileCount = 7;

/**
 * @brief The list, in the order of `ListedFile`.
 *
 * Each upload ceiling is the most the file's own reader takes, so no upload
 * is cut when it is read: the settings file `kSettingsFileBytesMax`
 * (`core/settings/settings_table.hpp`), the emulator's configuration and the
 * saved configurations `kStoredBytesMax`
 * (`interface/admin-machine/machine_store.hpp`), and the Wi-Fi settings, whose
 * reader names no limit, `kBodyBytesMax`, the most a request carries. No
 * ceiling lies above `kBodyBytesMax`, as the frame refuses a larger body
 * before any route sees it; `listed_files.cpp` stops the build otherwise.
 *
 * @return The entries, filled in `listed_files.cpp`.
 */
[[nodiscard]] const std::array<ListedFileEntry, kListedFileCount> &ListedFiles();

/**
 * @brief The entry a route names.
 * @param path A request's path without its query, as written.
 * @return The entry whose route, `kListedFileRoutePrefix` and its name, is @p path byte for byte; none for any other path, a path to the password file or a kernel among them.
 */
[[nodiscard]] std::optional<ListedFileEntry> ListedFileAt(std::string_view path);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_LISTED_FILES_LISTED_FILES_HPP_
