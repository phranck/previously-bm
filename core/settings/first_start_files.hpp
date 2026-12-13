/**
 * @file first_start_files.hpp
 * @brief The files in the card's root that decide a card's first start, each
 *        by its name and its path.
 *
 * A card's first start is a start where the card holds no settings file yet
 * (`CardSettings::FileFound()` in
 * `boards/raspberry-pi/settings/card_settings.hpp`). What it does follows
 * from four files: the settings file, whose absence makes the start a first
 * one, the command line, whose settings stay, and the two files Raspberry Pi
 * Imager writes its customization into, `user-data` and `network-config`
 * (`boards/raspberry-pi/admin/first_start_card.hpp`). The kernel reads them
 * by the paths here, and a test build's routes read, replace and remove them
 * by the names here (`interface/admin-test/test_routes.hpp`), so a check runs
 * a first start with nobody at the Pi. Pure lookups, so
 * `core/settings/first_start_files_test.cpp` tests them on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_SETTINGS_FIRST_START_FILES_HPP_
#define PRVSLY_CORE_SETTINGS_FIRST_START_FILES_HPP_

#include "core/settings/settings.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace prvsly {

/** @brief A file in the card's root that decides a card's first start. */
enum class FirstStartFile : std::uint8_t {
  kUserData,       ///< `user-data`, cloud-init's file the Imager writes the hostname and the keyboard layout into; the default.
  kNetworkConfig,  ///< `network-config`, cloud-init's file the Imager writes the Wi-Fi network into.
  kCommandLine,    ///< `cmdline.txt`, the command line the firmware hands the kernel, with settings that win over none in the settings file.
  kSettings,       ///< `PRVSLY_SETTINGS_FILE`, the settings file; a card without it is on its first start.
};

/// What a path from the card's root starts with: `"/"`. A file's name is its path without it.
inline constexpr std::string_view kCardRoot = "/";

/// The most bytes one of the files has where the kernel reads it whole or a
/// test build replaces it: `16384`, as many as `input::kImagerUserDataBytesMax`
/// (`core/input/imager_keyboard.hpp`), the largest of the kernel's own limits.
inline constexpr std::size_t kFirstStartFileBytesMax = 16384;

/** @brief Where one of the files lies on the card. */
struct FirstStartFilePlace {
  FirstStartFile file = FirstStartFile::kUserData;  ///< The file; `kUserData` by default.
  std::string_view path{};                          ///< Its path from the card's root, as `"/user-data"`; empty by default.
};

/// Every file of a first start with its path, in the order of `FirstStartFile`.
inline constexpr std::array<FirstStartFilePlace, 4> kFirstStartFiles{{
    {.file = FirstStartFile::kUserData, .path = "/user-data"},
    {.file = FirstStartFile::kNetworkConfig, .path = "/network-config"},
    {.file = FirstStartFile::kCommandLine, .path = "/cmdline.txt"},
    {.file = FirstStartFile::kSettings, .path = "/" PRVSLY_SETTINGS_FILE},
}};

/**
 * @brief The path of a file of the first start.
 * @param file The file.
 * @return Its path from the card's root, as `"/user-data"`.
 */
[[nodiscard]] constexpr std::string_view FirstStartFilePath(FirstStartFile file) {
  for (const FirstStartFilePlace &place : kFirstStartFiles) {
    if (place.file == file) {
      return place.path;
    }
  }
  return {};
}

/**
 * @brief The name of a file of the first start.
 * @param file The file.
 * @return Its name in the card's root, as `"user-data"`: its path without
 *         `kCardRoot`.
 */
[[nodiscard]] constexpr std::string_view FirstStartFileName(FirstStartFile file) { return FirstStartFilePath(file).substr(kCardRoot.size()); }

/**
 * @brief The file of the first start a name names.
 * @param name A name, any text.
 * @return The file whose `FirstStartFileName()` is exactly @p name;
 *         `std::nullopt` for any other text, a path and a name in another
 *         case among them.
 */
[[nodiscard]] constexpr std::optional<FirstStartFile> FindFirstStartFile(std::string_view name) {
  for (const FirstStartFilePlace &place : kFirstStartFiles) {
    if (FirstStartFileName(place.file) == name) {
      return place.file;
    }
  }
  return std::nullopt;
}

}  // namespace prvsly

#endif  // PRVSLY_CORE_SETTINGS_FIRST_START_FILES_HPP_
