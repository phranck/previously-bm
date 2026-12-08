/**
 * @file known_systems.hpp
 * @brief The systems the admin knows: six prepared disks from NeXTSTEP 2.2 to OPENSTEP 4.2, what each is called, and what one takes on the card.
 *
 * A request names a system by its identifier, and the identifier is looked up
 * here, so nothing a request sends reaches the card but what this table
 * names. The table is the Python admin's (`admin/previously/systems.py` in
 * phranck/previously), with what a fetch of each archive needs: the size and
 * digest of the archive as it was published, and of the archive the own
 * mirror holds. `interface/admin-setup` names the sources, makes the
 * addresses and does the fetch. Pure, so `known_systems_test.cpp` tests it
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
  std::string_view item{};         ///< What archive.org calls the item that holds the archive, such as `nextstep-3.3-hd-image-with-previous.-7z`, which with `archive` makes the address; empty by default.
  std::uint64_t archive_bytes = 0; ///< The published archive's size in bytes, which `GET /api/setup` answers as `size`; `0` by default.
  std::string_view digest{};       ///< The published archive's SHA-1 as 40 lowercase hex digits, as archive.org's metadata of the item gives it on 28 September 2026 and WinWorld serves it byte for byte; a fetch that arrives as anything else is refused; empty by default.
  std::uint64_t mirror_bytes = 0;  ///< The size in bytes of the archive the own mirror holds, `<identifier>.7z`: the disk and the three ROMs packed anew, without the published archive's other files; `0` by default.
  std::string_view mirror_digest{};  ///< That archive's SHA-1 as 40 lowercase hex digits, against which a fetch from the mirror is checked, never against the `.sha256` file beside it; empty by default.
};

/// Every system there is, oldest first, as `GET /api/setup` lists them.
inline constexpr std::array<KnownSystem, 6> kKnownSystems{{
    {.identifier = "nextstep-2.2", .name = "NeXTSTEP 2.2", .archive = "Nextstep 2.2 HD Image With Previous.7z", .item = "nextstep-2.2-hd-image-with-previous.-7z", .archive_bytes = 23459626, .digest = "08bfba677ba7752a84ca9278a2fb3a6e2e7143de", .mirror_bytes = 21030069, .mirror_digest = "bc226e105ee311f291847c593c28226bd6546328"},
    {.identifier = "nextstep-3.0", .name = "NeXTSTEP 3.0", .archive = "Nextstep 3.0 HD Image With Previous.7z", .item = "nextstep-3.0-hd-image-with-previous.-7z", .archive_bytes = 25500729, .digest = "bbdc5d1b2c5a7b4c36ebb04875c409a102fc76db", .mirror_bytes = 23093677, .mirror_digest = "2a7f9ee549d54a0533bd476ab357b27cab3c48c1"},
    {.identifier = "nextstep-3.2", .name = "NeXTSTEP 3.2", .archive = "Nextstep 3.2 HD Image With Previous.7z", .item = "nextstep-3.2-hd-image-with-previous.-7z", .archive_bytes = 39160503, .digest = "c1eb7db454707c134f5351115c9a4d53058f4813", .mirror_bytes = 36688357, .mirror_digest = "26050bdcfc0c8be3f70a04c805c7d793c60d8fda"},
    {.identifier = "nextstep-3.3", .name = "NeXTSTEP 3.3", .archive = "Nextstep 3.3 HD Image With Previous.7z", .item = "nextstep-3.3-hd-image-with-previous.-7z", .archive_bytes = 60508875, .digest = "504f587e140de5a907de40dc3c0b3a8419d3b026", .mirror_bytes = 58434146, .mirror_digest = "3c59722793b708262402880f6b9466c9caef52ca"},
    {.identifier = "openstep-4.0", .name = "OPENSTEP 4.0", .archive = "Openstep 4.0 HD Image With Previous.7z", .item = "openstep-4.0-hd-image-with-previous.-7z", .archive_bytes = 74558432, .digest = "0521fd7e2e3954757699efd2e96d3f6895532fd1", .mirror_bytes = 62496478, .mirror_digest = "480949f9ce3f5a9e61f11408332b5b652a5504f6"},
    {.identifier = "openstep-4.2", .name = "OPENSTEP 4.2", .archive = "Openstep 4.2 HD Image With Previous.7z", .item = "openstep-4.2-hd-image-with-previous.-7z", .archive_bytes = 75010299, .digest = "580f900a630ea2b5e4b38ed652582b749705f21c", .mirror_bytes = 62454757, .mirror_digest = "10de39ac1772a9d871bf3a28e640717213758d68"},
}};

/// The system a machine that has just been set up boots: `nextstep-3.3`, the last release NeXT made for its own hardware.
inline constexpr std::string_view kDefaultSystem = "nextstep-3.3";

/// The file in the card's root that names the system the first start fetches: `/first-system.txt`. Its first line is the system's identifier. Each card image of a release holds it with one system (`scripts/build/card_image.py`), which Raspberry Pi Imager's entry for that system writes, and the first start removes it once the system is on the card.
inline constexpr std::string_view kFirstSystemFile = "/first-system.txt";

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
