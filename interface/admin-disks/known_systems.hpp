/**
 * @file known_systems.hpp
 * @brief The systems the admin knows: six prepared disks from NeXTSTEP 2.2 to OPENSTEP 4.2, what each is called, and what one takes on the card.
 *
 * A request names a system by its identifier, and the identifier is looked up
 * here, so nothing a request sends reaches the card but what this table
 * names. The table is the Python admin's (`admin/previously/systems.py` in
 * phranck/previously), without the addresses and digests a download needs,
 * which this module does not do. Pure, so `known_systems_test.cpp` tests it
 * on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_DISKS_KNOWN_SYSTEMS_HPP_
#define PRVSLY_INTERFACE_ADMIN_DISKS_KNOWN_SYSTEMS_HPP_

#include <array>
#include <cstdint>
#include <string_view>

namespace prvsly::admin {

/** @brief One prepared system. */
struct KnownSystem {
  std::string_view identifier{};   ///< What a request names it by, such as `nextstep-3.3`; empty by default.
  std::string_view name{};         ///< What it is called, such as `NeXTSTEP 3.3`; empty by default.
  std::string_view archive{};      ///< The archive it comes in, such as `Nextstep 3.3 HD Image With Previous.7z`; empty by default.
  std::uint64_t archive_bytes = 0; ///< The archive's size in bytes, which `GET /api/setup` answers as `size`; `0` by default.
};

/// Every system there is, oldest first, as `GET /api/setup` lists them.
inline constexpr std::array<KnownSystem, 6> kKnownSystems{{
    {.identifier = "nextstep-2.2", .name = "NeXTSTEP 2.2", .archive = "Nextstep 2.2 HD Image With Previous.7z", .archive_bytes = 23459626},
    {.identifier = "nextstep-3.0", .name = "NeXTSTEP 3.0", .archive = "Nextstep 3.0 HD Image With Previous.7z", .archive_bytes = 25500729},
    {.identifier = "nextstep-3.2", .name = "NeXTSTEP 3.2", .archive = "Nextstep 3.2 HD Image With Previous.7z", .archive_bytes = 39160503},
    {.identifier = "nextstep-3.3", .name = "NeXTSTEP 3.3", .archive = "Nextstep 3.3 HD Image With Previous.7z", .archive_bytes = 60508875},
    {.identifier = "openstep-4.0", .name = "OPENSTEP 4.0", .archive = "Openstep 4.0 HD Image With Previous.7z", .archive_bytes = 74558432},
    {.identifier = "openstep-4.2", .name = "OPENSTEP 4.2", .archive = "Openstep 4.2 HD Image With Previous.7z", .archive_bytes = 75010299},
}};

/// The system a machine that has just been set up boots: `nextstep-3.3`, the last release NeXT made for its own hardware.
inline constexpr std::string_view kDefaultSystem = "nextstep-3.3";

/// What one of these disks takes once it is unpacked: `2012774400` bytes, measured on `NS33_2GB.dd`. All six are two gigabyte disks.
inline constexpr std::uint64_t kUnpackedBytes = 2'012'774'400;

/// What is left over after a large write, so a card filling up is a refusal before the write rather than a write that stops half way: `500000000` bytes.
inline constexpr std::uint64_t kSpareBytes = 500'000'000;

/// What has to be free before a system is put on the card: the disk and the margin, `2512774400` bytes, which `GET /api/setup` answers as `needs`.
inline constexpr std::uint64_t kRoomBytes = kUnpackedBytes + kSpareBytes;

/// The least a file in a system's own folder can be and still be its disk: `536870912` bytes, 512 MiB. The rest of what the archives hold is ROMs and small files.
inline constexpr std::uint64_t kSmallestDiskBytes = std::uint64_t{512} * 1024 * 1024;

/// What a disk image is called once it is on the card, after the system's identifier: `.dd`.
inline constexpr std::string_view kDiskSuffix = ".dd";

/// What ends an archive's name: `.7z`. A disk unpacked as the archive comes lies in a folder named after the archive without it.
inline constexpr std::string_view kArchiveSuffix = ".7z";

/**
 * @brief The system a request names.
 * @param identifier What the request sent, any text.
 * @return The system of that identifier; `nullptr` for any other text.
 */
[[nodiscard]] const KnownSystem *FindSystem(std::string_view identifier);

/// What separates a system's identifier from its release number: `'-'`, as in `nextstep-3.3`.
inline constexpr char kReleaseMark = '-';

/// What separates the words of the line a disk names its release in: `' '`.
inline constexpr char kReleaseWordMark = ' ';

/// What ends that line: `'\n'`.
inline constexpr char kReleaseLineEnd = '\n';

/**
 * @brief A system's release number: what its identifier holds after `kReleaseMark`.
 * @param system The system.
 * @return The number, such as `3.3` for `nextstep-3.3` and `4.2` for `openstep-4.2`.
 */
[[nodiscard]] std::string_view ReleaseOf(const KnownSystem &system);

/**
 * @brief The system whose release the version file of a disk names (`kVersionFilePath` in `disk_release.hpp`).
 *
 * Only the first line counts, up to `kReleaseLineEnd`. One of its words,
 * between `kReleaseWordMark`s, is a system's release number, whole: NeXTSTEP
 * 3.3 writes `3.3`, and OPENSTEP 4.2 writes `OPENSTEP 4.2 for Mach`.
 *
 * @param text The file's text, or its start; any text.
 * @return The system of the first word that is a release number; `nullptr` if no word is, also for an empty text.
 */
[[nodiscard]] const KnownSystem *FindSystemOfRelease(std::string_view text);

/**
 * @brief The folder a system's archive unpacks into as it comes: the archive's name without `kArchiveSuffix`.
 * @param system The system.
 * @return The folder's name, such as `Nextstep 3.3 HD Image With Previous`.
 */
[[nodiscard]] std::string_view UnpackedFolderName(const KnownSystem &system);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_DISKS_KNOWN_SYSTEMS_HPP_
