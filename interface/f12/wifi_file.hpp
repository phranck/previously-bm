/**
 * @file wifi_file.hpp
 * @brief The Wi-Fi file on the card, as the Control Board's Network panel reads
 *        it and writes it back.
 *
 * The menu passes `PRVSLY_WIFI_CONFIG_PATH` (`core/settings/settings.h`), the
 * card's root whatever the `root` setting says, which is the file the Pi
 * joins its network from (`kWpaConfig` in
 * `boards/raspberry-pi/network/link.cpp`). The text itself is
 * `core/network/wifi_config.hpp`'s. Only the emulator's thread calls it. The
 * admin replaces the file too (`POST /api/file/wifi`), so both
 * calls hold the turn at the files both write
 * (`core/storage/shared_files.hpp`) while they have it open.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_WIFI_FILE_HPP_
#define PRVSLY_INTERFACE_F12_WIFI_FILE_HPP_

#include "core/network/wifi_config.hpp"

#include <span>
#include <string_view>

namespace prvsly::f12 {

/**
 * @brief Reads the Wi-Fi file.
 * @param path Its path, not `NULL`.
 * @param out Where its text goes, `kWifiConfigBytesMax` bytes for every file
 *        the menu writes; a longer file is read as far as @p out reaches.
 * @return The text read, a view into @p out; empty where there is no file or
 *         it can't be read, as `ParseWifiConfig()` takes no file.
 */
std::string_view ReadWifiFile(const char *path, std::span<char> out);

/**
 * @brief Writes the Wi-Fi file, in place of what it held.
 * @param path Its path, not `NULL`.
 * @param config The name, password and country, checked by the caller
 *        (`WifiConfigFault()`).
 * @return `true` once the whole file is written; `false` where its text
 *         doesn't fit `kWifiConfigBytesMax` bytes, the file can't be opened,
 *         or the card takes less than all of it.
 */
bool WriteWifiFile(const char *path, const WifiConfig &config);

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_WIFI_FILE_HPP_
