/**
 * @file next_blanks.hpp
 * @brief The blank disk images New Blank Disk... makes: each one's name as the
 *        menu shows it, the file it is written to and its size, for the hard
 *        disks of a SCSI target and the floppies of the floppy drive.
 *
 * One table for every place that offers or writes a blank disk: the F12
 * menu's New Blank Disk... lists the names (`interface/f12`), writes the
 * images (`emulator/previous/machine/blank_disks.hpp`), and today's menu does
 * the same through `prvsly_next_blank_name()` and `prvsly_next_make_blank()`
 * (`src/port/menu.c`). The sizes are those of the empty disks Previous comes
 * with, the NeXT's own drives, which Previous recognises by their size; the
 * images are all zeros for NeXTSTEP's BuildDisk (or Disk.app) to label.
 * Optical disks come formatted, so none is made for them.
 *
 * Pure, so `next_blanks_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NEXT_NEXT_BLANKS_HPP_
#define PRVSLY_CORE_NEXT_NEXT_BLANKS_HPP_

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::next {

/** @brief One blank disk image the menu can make. */
struct BlankDisk {
  /// What the menu calls it, as `"660 MB"`; empty by default. A string
  /// literal, so its characters end in a NUL, which today's menu hands to C.
  std::string_view name{};
  /// The file it is written to in the card's disks folder, as `"blank660.sd"`;
  /// empty by default. Its extension is a disk image's (`kImageTypes`), `.sd`
  /// for a hard disk and `.fd` for a floppy. A string literal as well.
  std::string_view file{};
  std::uint64_t bytes = 0;  ///< Its size in bytes; `0` by default, nothing.
};

/// The hard disks a SCSI target takes, from 105 MB to 2.8 GB. Two are for
/// NeXTSTEP before 2.0, which recognises other sizes than later ones.
inline constexpr std::array<BlankDisk, 9> kHardDiskBlanks{{
    {.name = "105 MB", .file = "blank105.sd", .bytes = 110100480ULL},
    {.name = "250 MB", .file = "blank250.sd", .bytes = 262144000ULL},
    {.name = "330 MB", .file = "blank330.sd", .bytes = 346030080ULL},
    {.name = "340 MB, for NeXTSTEP before 2.0", .file = "blank349x.sd", .bytes = 366305280ULL},
    {.name = "400 MB", .file = "blank400.sd", .bytes = 419430400ULL},
    {.name = "660 MB", .file = "blank660.sd", .bytes = 692060160ULL},
    {.name = "660 MB, for NeXTSTEP before 2.0", .file = "blank660x.sd", .bytes = 692649984ULL},
    {.name = "1.4 GB", .file = "blank1400.sd", .bytes = 1468006400ULL},
    {.name = "2.8 GB", .file = "blank2800.sd", .bytes = 2936012800ULL},
}};

/// The floppies the floppy drive takes: 720 KB, 1.44 MB and 2.88 MB.
inline constexpr std::array<BlankDisk, 3> kFloppyBlanks{{
    {.name = "720 KB", .file = "blank720.fd", .bytes = 737280ULL},
    {.name = "1.44 MB", .file = "blank1440.fd", .bytes = 1474560ULL},
    {.name = "2.88 MB", .file = "blank2880.fd", .bytes = 2949120ULL},
}};

/// The hard disk New Blank Disk... has chosen when it opens: the 660 MB one,
/// `kHardDiskBlanks`' sixth, which the approved mockup chooses.
inline constexpr std::size_t kDefaultHardDiskBlank = 5;
/// The floppy it has chosen: the 1.44 MB one, `kFloppyBlanks`' second, the
/// size a floppy of the NeXT's usually is.
inline constexpr std::size_t kDefaultFloppyBlank = 1;

/**
 * @brief The names of a table's blank disks.
 * @tparam Count How many disks the table has.
 * @param blanks The table.
 * @return Their names, in the table's order.
 */
template <std::size_t Count>
constexpr std::array<std::string_view, Count> NamesOf(const std::array<BlankDisk, Count> &blanks) {
  std::array<std::string_view, Count> names{};
  std::ranges::transform(blanks, names.begin(), &BlankDisk::name);
  return names;
}

/** @brief Which blank disks a drive takes. */
enum class BlankKind : std::uint8_t {
  HardDisk,  ///< The hard disks of `kHardDiskBlanks`, for a SCSI target; the default.
  Floppy,    ///< The floppies of `kFloppyBlanks`, for the floppy drive.
};

/**
 * @brief The blank disks of a kind.
 * @param kind The kind.
 * @return Its table, in the order the menu lists them.
 */
[[nodiscard]] std::span<const BlankDisk> BlanksOf(BlankKind kind);

/**
 * @brief The names of the blank disks of a kind, as a list shows them.
 * @param kind The kind.
 * @return Each one's `BlankDisk::name`, in the order of `BlanksOf()`.
 */
[[nodiscard]] std::span<const std::string_view> BlankNamesOf(BlankKind kind);

/**
 * @brief The blank disk New Blank Disk... has chosen when it opens for a kind.
 * @param kind The kind.
 * @return Its place in the kind's table: `kDefaultHardDiskBlank` or
 *         `kDefaultFloppyBlank`.
 */
[[nodiscard]] std::size_t DefaultBlankOf(BlankKind kind);

/**
 * @brief The kind of blank disk a drive of the Disks panel takes.
 * @param drive The drive's row in the Disks panel's list, from `0`: the SCSI
 *        targets, then the optical drives, then the floppy drive
 *        (`kDrives` in `core/next/next_choices.hpp`).
 * @return The hard disks for a SCSI target, the floppies for the floppy
 *         drive; none for an optical drive, which comes formatted, and for a
 *         row past the drives.
 */
[[nodiscard]] std::optional<BlankKind> BlankKindFor(std::size_t drive);

}  // namespace prvsly::next

#endif  // PRVSLY_CORE_NEXT_NEXT_BLANKS_HPP_
