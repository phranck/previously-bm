/**
 * @file next_blanks.cpp
 * @brief The blank disk images New Blank Disk... makes: see
 *        `next_blanks.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/next/next_blanks.hpp"

#include "core/next/next_choices.hpp"

#include <array>

namespace prvsly::next {

namespace {

/// The floppy drive's row in the Disks panel's list: after the SCSI targets
/// and the optical drives.
constexpr std::size_t kFloppyRow = kScsiTargets + kOpticalDrives;

/// The hard disks' names, derived from `kHardDiskBlanks`.
constexpr std::array kHardDiskNames = NamesOf(kHardDiskBlanks);
/// The floppies' names, derived from `kFloppyBlanks`.
constexpr std::array kFloppyNames = NamesOf(kFloppyBlanks);

}  // namespace

std::span<const BlankDisk> BlanksOf(BlankKind kind) {
  return kind == BlankKind::Floppy ? std::span<const BlankDisk>{kFloppyBlanks} : std::span<const BlankDisk>{kHardDiskBlanks};
}

std::span<const std::string_view> BlankNamesOf(BlankKind kind) {
  return kind == BlankKind::Floppy ? std::span<const std::string_view>{kFloppyNames} : std::span<const std::string_view>{kHardDiskNames};
}

std::size_t DefaultBlankOf(BlankKind kind) { return kind == BlankKind::Floppy ? kDefaultFloppyBlank : kDefaultHardDiskBlank; }

std::optional<BlankKind> BlankKindFor(std::size_t drive) {
  if (drive < kScsiTargets) {
    return BlankKind::HardDisk;
  }
  if (drive == kFloppyRow) {
    return BlankKind::Floppy;
  }
  return std::nullopt;
}

}  // namespace prvsly::next
