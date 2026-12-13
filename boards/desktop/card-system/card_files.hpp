/**
 * @file card_files.hpp
 * @brief The files a release's card image holds for one system: the system's
 *        disk and the NeXT's ROMs, unpacked from the own mirror's archive, and
 *        `previous.cfg` for the card's machine starting that disk.
 *
 * A card the Pi fetched its system onto holds the disk as
 * `/disks/<identifier>.dd` and the archive's ROMs in `/roms`
 * (`interface/admin-setup/system_fetch.hpp`). A card image of a release holds
 * the same files before its first start (`scripts/build/card_image.py`), so
 * they are unpacked here with the Pi's own reader and decoder
 * (`interface/admin-setup/seven_zip.hpp`, `disk_unpacker.hpp`) and checked as
 * the Pi checks them: the archive against the size and SHA-1 the table of
 * systems names for the mirror's archive, each ROM and the disk against the
 * CRC the archive names. `previous.cfg` is the admin's machine of the catalogue
 * (`ApplySettled()`) starting from that disk (`ApplyStartDisk()`), so the NeXT
 * starts the system at once. Pure but for the files it writes, so
 * `card_files_test.cpp` tests it on the host with a small archive.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_DESKTOP_CARD_SYSTEM_CARD_FILES_HPP_
#define PRVSLY_BOARDS_DESKTOP_CARD_SYSTEM_CARD_FILES_HPP_

#include "interface/admin-disks/known_systems.hpp"
#include "interface/admin-machine/machine_catalogue.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace prvsly::card_system {

/// The machine every card image starts as: `"nextcube-turbo"`, of the catalogue (`kCatalogue`). Its owner switches it later in the Web Admin or the Cockpit.
inline constexpr std::string_view kCardMachine = "nextcube-turbo";

/** @brief How unpacking a system's archive onto a card ended. */
enum class UnpackEnd : std::uint8_t {
  kDone,             ///< The disk and the ROMs are on the card; the default.
  kNotTheArchive,    ///< The archive has another size or SHA-1 than the table names for the mirror's.
  kNoDisk,           ///< The archive's headers name no disk that can be unpacked, or several.
  kRomsBroken,       ///< The archive holds no three ROMs, or one does not unpack to its CRC.
  kDiskBroken,       ///< The disk does not unpack to its size and CRC.
  kNotWritten,       ///< A file could not be written to the card's folder.
};

/**
 * @brief What a person is told of how unpacking ended.
 * @param end How it ended.
 * @return A sentence without its full stop, such as `the archive holds no disk`.
 */
[[nodiscard]] std::string_view UnpackEndText(UnpackEnd end);

/**
 * @brief Unpacks a system's archive into a card's folder: the disk as the
 *        system's named disk (`NamedDiskPath()`) and the ROMs into `kRomsPath`,
 *        each under the name the archive gives it.
 *
 * Nothing is written before the archive is found to be the mirror's. A disk
 * that does not unpack whole leaves no file behind.
 *
 * @param archive The archive's bytes, as the mirror serves `<identifier>.7z`.
 * @param system The system it is the archive of.
 * @param card The folder that becomes the card's root; the folders `disks`
 *        and `roms` are made in it where it has none.
 * @param smallest_disk_bytes The least a file in the archive has to be to be
 *        its disk; `kSmallestDiskBytes` by default, and smaller in the tests,
 *        whose archive holds a small disk.
 * @return How it ended.
 */
[[nodiscard]] UnpackEnd UnpackSystem(std::vector<std::uint8_t> archive, const admin::KnownSystem &system, const std::filesystem::path &card,
                                     std::uint64_t smallest_disk_bytes = admin::kSmallestDiskBytes);

/**
 * @brief The text of `previous.cfg` for a machine of the catalogue that
 *        starts a system's disk.
 * @param system The system, whose named disk the machine starts from.
 * @param machine The machine, settled as the admin settles one.
 * @return The text; none if the disk's path is longer than Previous's
 *         settings hold.
 */
[[nodiscard]] std::optional<std::string> CardConfig(const admin::KnownSystem &system, const admin::CatalogueMachine &machine);

/**
 * @brief Writes `previous.cfg` into a card's folder for `kCardMachine` starting
 *        a system's disk (`CardConfig()`), where the emulator reads it
 *        (`PRVSLY_NEXT_CONFIG_FILE` in the card's root).
 * @param system The system.
 * @param card The folder that becomes the card's root.
 * @return `true` once the file is written whole.
 */
[[nodiscard]] bool WriteCardConfig(const admin::KnownSystem &system, const std::filesystem::path &card);

}  // namespace prvsly::card_system

#endif  // PRVSLY_BOARDS_DESKTOP_CARD_SYSTEM_CARD_FILES_HPP_
