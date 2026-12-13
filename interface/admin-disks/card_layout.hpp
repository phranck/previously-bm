/**
 * @file card_layout.hpp
 * @brief Where the disks, their copies and the discs lie on the card, and what the admin reads off their names.
 *
 * The card holds the disks in `/disks`, the folder the Cockpit's Insert
 * Disk... opens on (`next::kDisksFolder`), the copies of them in
 * `/disks/backups` and the discs in `/disks/discs`, as the Python admin keeps
 * them beside each other. A system's disk is `/disks/<identifier>.dd`, or the
 * first large file in the folder its archive unpacks into, which is where the
 * archive leaves it. That is where the setup looks for a system's disk; the
 * system the machine boots is read from inside its disk, whatever the disk is
 * named (`disk_release.hpp`). Every path here is built from these folders and
 * from the table of systems, or from a name the card listed, so a name a request sends
 * is matched against a listing and never joined into a path. Pure but for
 * the store it is given, so `disk_routes_test.cpp` tests it on the host with
 * one in memory.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_DISKS_CARD_LAYOUT_HPP_
#define PRVSLY_INTERFACE_ADMIN_DISKS_CARD_LAYOUT_HPP_

#include "core/next/next_folder.hpp"
#include "core/text/text_line.hpp"
#include "interface/admin-disks/disk_store.hpp"
#include "interface/admin-disks/known_systems.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace prvsly::admin {

/// The folder of the disks: `/disks`, the card's `next::kDisksFolder`.
inline constexpr std::string_view kDisksPath = "/disks";

/// The folder of the NeXT's ROMs: `/roms`, the card's `next::kRomsFolder`, which the fetch of a system fills from the system's archive.
inline constexpr std::string_view kRomsPath = "/roms";

/// The folder of the copies of the disks, inside it: `/disks/backups`.
inline constexpr std::string_view kBackupsPath = "/disks/backups";

/// The folder of the discs, inside it as well: `/disks/discs`.
inline constexpr std::string_view kDiscsPath = "/disks/discs";

/// What stands between a copy's system and its number in the copy's name, as in `nextstep-3.3_2.dd`: `'_'`, which no identifier holds.
inline constexpr char kCopyNumberMark = '_';

/// What ends the name of a file being written, after the name it takes once it is whole: `.new`, as the card's other files that are replaced whole have it.
inline constexpr std::string_view kUnfinishedSuffix = ".new";

/// The names a disc goes by, in any case: `.iso`, `.img`, `.dd`, `.raw` and `.cdr`, as NeXT's media arrive.
inline constexpr std::array<std::string_view, 5> kDiscSuffixes{".iso", ".img", ".dd", ".raw", ".cdr"};

/// Where an image that is ISO 9660 says so: byte `32769`, the second field of the first volume descriptor in the seventeenth sector of 2048 bytes.
inline constexpr std::uint64_t kIsoSignatureOffset = 0x8001;

/// What it says there: `CD001`.
inline constexpr std::string_view kIsoSignature = "CD001";

/** @brief The folders one answer lists at a time: one it goes through, and the one a system's disk is looked for in, which `DiskOf()` lists while the first is being gone through. */
struct Listings {
  next::CardFolder folder;   ///< A folder of copies or discs; empty at the start.
  next::CardFolder systems;  ///< A system's own folder; empty at the start.
  next::CardFolder disks;    ///< `kDisksPath` as `AnySystemOnCard()` reads it, apart from `folder`, so a status written into an answer leaves the folder a route goes through as it was; empty at the start.
};

/**
 * @brief A path from a folder and a name in it.
 * @param folder The folder's path.
 * @param name The name.
 * @return The folder, `/` and the name; none if that is longer than a `TextLine` holds.
 */
[[nodiscard]] std::optional<TextLine> PathIn(std::string_view folder, std::string_view name);

/**
 * @brief A path with `kUnfinishedSuffix` after it.
 * @param path The path.
 * @return The path of the file written until it takes @p path; none if that is longer than a `TextLine` holds.
 */
[[nodiscard]] std::optional<TextLine> UnfinishedPath(std::string_view path);

/**
 * @brief Where a system's disk lies under the system's own name: `/disks/<identifier>.dd`, the file a fetch writes and the first place `DiskOf()` looks.
 * @param system The system.
 * @return The path; none if it is longer than a `TextLine` holds.
 */
[[nodiscard]] std::optional<TextLine> NamedDiskPath(const KnownSystem &system);

/**
 * @brief Where a system's disk is.
 * @param store The machine.
 * @param system The system.
 * @param scratch Where the folder its archive unpacks into is listed; its rows are lost.
 * @return `/disks/<identifier>.dd` if that is a file; otherwise the first file of at least `kSmallestDiskBytes` in the folder its archive unpacks into, by name; none if the system is not on the card.
 */
[[nodiscard]] std::optional<TextLine> DiskOf(DiskStore &store, const KnownSystem &system, next::CardFolder &scratch);

/**
 * @brief Whether any system's disk is on the card, as `DiskOf()` finds one, with one listing of `kDisksPath` in place of a look for each name.
 *
 * On the card a look for a name that is not there reads the whole folder, so
 * looking for each system's file and folder reads `kDisksPath` twelve times on
 * a card without a system. Here the folder is listed once, and `DiskOf()` is
 * asked only for a system whose file or folder the listing holds, by name in
 * any case, as the card's FAT finds names. Where the listing is not complete
 * (`next::CardFolder::Complete()`) or the folder cannot be listed, every
 * system is asked, so the answer is `DiskOf()`'s in every case.
 *
 * @param store The machine.
 * @param listings Where `kDisksPath` is listed (`Listings::disks`) and a system's own folder (`Listings::systems`); their rows are lost.
 * @return `true` if `DiskOf()` finds a disk for one of `kKnownSystems`.
 */
[[nodiscard]] bool AnySystemOnCard(DiskStore &store, Listings &listings);

/** @brief What a copy's name says. */
struct CopyName {
  const KnownSystem *system = nullptr;  ///< The system it is a copy of; `nullptr` if the name names none. `nullptr` by default.
  std::string_view identifier{};        ///< The part before `kCopyNumberMark`, or the whole name without `kDiskSuffix`; empty by default.
  std::string_view rest{};              ///< The part after it without `kDiskSuffix`, the copy's number; empty by default.
  std::optional<std::uint64_t> number;  ///< That part as a number; none if it is none. None by default.
};

/**
 * @brief Reads a copy's name.
 * @param name A file's name in `kBackupsPath`, which ends in `kDiskSuffix`.
 * @return What it says, as `CopyName` describes.
 */
[[nodiscard]] CopyName ReadCopyName(std::string_view name);

/**
 * @brief The name of a system's next copy: its identifier, `kCopyNumberMark`, one more than the highest number its copies have, and `kDiskSuffix`.
 * @param store The machine.
 * @param system The system.
 * @param scratch Where the copies are listed; its rows are lost.
 * @return The name, such as `nextstep-3.3_1.dd` for a system with no copy yet.
 */
[[nodiscard]] TextLine NextCopyName(DiskStore &store, const KnownSystem &system, next::CardFolder &scratch);

/**
 * @brief Whether a file's name is a disc's.
 * @param name The name.
 * @return `true` if it ends in one of `kDiscSuffixes`, in any case.
 */
[[nodiscard]] bool IsDiscName(std::string_view name);

/**
 * @brief Whether an image says it is ISO 9660, which NeXTSTEP mounts nowhere: its own CDs are a variation of 4.3BSD's FFS.
 * @param store The machine.
 * @param path The image's path.
 * @return `true` if `kIsoSignature` stands at `kIsoSignatureOffset`; `false` otherwise and for an image that cannot be read.
 */
[[nodiscard]] bool IsIso9660(DiskStore &store, std::string_view path);

/**
 * @brief The disk the machine boots: the first drive that holds one, as Previous takes it.
 * @param slots The drives.
 * @return That drive's image; empty if no drive holds a disk.
 */
[[nodiscard]] std::string_view BootingImage(const Slots &slots);

/**
 * @brief Whether a file is the image in any drive.
 * @param slots The drives.
 * @param path The file's path.
 * @return `true` if a drive that holds a disk holds that one.
 */
[[nodiscard]] bool InADrive(const Slots &slots, std::string_view path);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_DISKS_CARD_LAYOUT_HPP_
