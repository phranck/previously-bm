/**
 * @file card_layout.cpp
 * @brief Where the disks, their copies and the discs lie on the card: see `card_layout.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-disks/card_layout.hpp"

#include "core/memory/span_at.hpp"
#include "core/numbers/whole_number.hpp"
#include "core/text/any_case.hpp"

#include <algorithm>
#include <array>
#include <span>

namespace prvsly::admin {

// The folder of the disks is the one the Control Board opens on.
static_assert(kDisksPath.substr(1) == next::kDisksFolder && kDisksPath.front() == next::kPathSeparator, "the admin's disks are the Control Board's");

std::optional<TextLine> PathIn(std::string_view folder, std::string_view name) {
  TextLine path;
  path << folder << next::kPathSeparator << name;
  if (path.View().size() != folder.size() + 1 + name.size()) {
    return std::nullopt;
  }
  return path;
}

std::optional<TextLine> UnfinishedPath(std::string_view path) {
  TextLine unfinished;
  unfinished << path << kUnfinishedSuffix;
  if (unfinished.View().size() != path.size() + kUnfinishedSuffix.size()) {
    return std::nullopt;
  }
  return unfinished;
}

namespace {

/**
 * @brief The name a system's disk has under the system's own name.
 * @param system The system.
 * @return `<identifier>.dd`.
 */
TextLine NamedDiskName(const KnownSystem &system) {
  TextLine name;
  name << system.identifier << kDiskSuffix;
  return name;
}

}  // namespace

std::optional<TextLine> NamedDiskPath(const KnownSystem &system) { return PathIn(kDisksPath, NamedDiskName(system).View()); }

std::optional<TextLine> DiskOf(DiskStore &store, const KnownSystem &system, next::CardFolder &scratch) {
  const std::optional<TextLine> named = NamedDiskPath(system);
  if (named && store.FileBytes(named->View())) {
    return named;
  }
  const std::optional<TextLine> folder = PathIn(kDisksPath, UnpackedFolderName(system));
  if (!folder || !store.List(folder->View(), scratch)) {
    return std::nullopt;
  }
  scratch.Sort();
  const std::span<const std::string_view> names = scratch.Names();
  const std::span<const bool> folders = scratch.Folders();
  for (std::size_t row = 0; row < names.size(); ++row) {
    if (At(folders, row)) {
      continue;
    }
    std::optional<TextLine> found = PathIn(folder->View(), At(names, row));
    const std::optional<std::uint64_t> bytes = found ? store.FileBytes(found->View()) : std::nullopt;
    if (bytes && *bytes >= kSmallestDiskBytes) {
      return found;
    }
  }
  return std::nullopt;
}

namespace {

/**
 * @brief Whether a listing of `kDisksPath` holds a name `DiskOf()` looks for: the system's own file, or the folder its archive unpacks into.
 * @param disks The listing.
 * @param system The system.
 * @return `true` if a file named `<identifier>.dd` or a folder named after the archive is in it, in any case.
 */
bool ListedAsDisk(const next::CardFolder &disks, const KnownSystem &system) {
  const TextLine named_file = NamedDiskName(system);
  const std::string_view unpacked = UnpackedFolderName(system);
  const std::span<const std::string_view> names = disks.Names();
  const std::span<const bool> folders = disks.Folders();
  for (std::size_t row = 0; row < names.size(); ++row) {
    if (EqualAnyCase(At(names, row), At(folders, row) ? unpacked : named_file.View())) {
      return true;
    }
  }
  return false;
}

}  // namespace

bool AnySystemOnCard(DiskStore &store, Listings &listings) {
  const bool listed = store.List(kDisksPath, listings.disks) && listings.disks.Complete();
  return std::ranges::any_of(kKnownSystems, [&store, &listings, listed](const KnownSystem &system) {
    return (!listed || ListedAsDisk(listings.disks, system)) && DiskOf(store, system, listings.systems).has_value();
  });
}

CopyName ReadCopyName(std::string_view name) {
  const std::string_view stem = name.ends_with(kDiskSuffix) ? name.substr(0, name.size() - kDiskSuffix.size()) : name;
  const std::size_t mark = stem.find(kCopyNumberMark);
  CopyName read;
  read.identifier = stem.substr(0, mark);
  read.rest = mark == std::string_view::npos ? std::string_view{} : stem.substr(mark + 1);
  read.system = FindSystem(read.identifier);
  read.number = WholeNumber<std::uint64_t>(read.rest);
  return read;
}

TextLine NextCopyName(DiskStore &store, const KnownSystem &system, next::CardFolder &scratch) {
  std::uint64_t highest = 0;
  if (store.List(kBackupsPath, scratch)) {
    for (const std::string_view name : scratch.Names()) {
      const CopyName copy = ReadCopyName(name);
      if (copy.system == &system && copy.number) {
        highest = std::max(highest, *copy.number);
      }
    }
  }
  TextLine name;
  name << system.identifier << kCopyNumberMark << highest + 1 << kDiskSuffix;
  return name;
}

bool IsDiscName(std::string_view name) {
  return std::ranges::any_of(kDiscSuffixes, [name](std::string_view suffix) { return EndsAnyCase(name, suffix); });
}

bool IsIso9660(DiskStore &store, std::string_view path) {
  std::array<char, kIsoSignature.size()> found{};
  return store.ReadAt(path, kIsoSignatureOffset, found) && std::string_view(found.data(), found.size()) == kIsoSignature;
}

std::string_view BootingImage(const Slots &slots) {
  const auto *booting = std::ranges::find_if(slots, &SlotState::inserted);
  return booting == slots.end() ? std::string_view{} : booting->image.View();
}

bool InADrive(const Slots &slots, std::string_view path) {
  return std::ranges::any_of(slots, [path](const SlotState &slot) { return slot.inserted && slot.image.View() == path; });
}

}  // namespace prvsly::admin
