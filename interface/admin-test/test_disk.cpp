/**
 * @file test_disk.cpp
 * @brief A test disk of zeros under a system's own name: see `test_disk.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-test/test_disk.hpp"

#include "interface/admin-disks/card_layout.hpp"
#include "interface/admin-disks/copy_job.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <span>

namespace prvsly::admin {

namespace {

/// The zeros one write hands the card: `kCopyPieceBytes` of them, as much as a piece of a copy, so the image goes in the same steps a copy takes.
constexpr std::array<char, kCopyPieceBytes> kZeros{};

/**
 * @brief Writes `kTestDiskBytes` zeros to the target the store has open, piece by piece.
 * @param store The machine, with the target open.
 * @return `true` once every piece is written; `false` at the first write the card refuses.
 */
bool WriteZeros(DiskStore &store) {
  for (std::uint64_t written = 0; written < kTestDiskBytes; written += kZeros.size()) {
    const std::size_t count = static_cast<std::size_t>(std::min<std::uint64_t>(kZeros.size(), kTestDiskBytes - written));
    if (!store.WriteTarget(std::span(kZeros).first(count))) {
      return false;
    }
  }
  return true;
}

}  // namespace

TestDiskMaking MakeTestDisk(DiskStore &store, const KnownSystem &system, next::CardFolder &scratch) {
  const std::optional<TextLine> named = NamedDiskPath(system);
  const std::optional<TextLine> folder = PathIn(kDisksPath, UnpackedFolderName(system));
  if (!named || !folder) {
    return TestDiskMaking::kFailed;
  }
  // Either is a disk the owner has (`DiskOf()`), which the image must never stand beside or in place of.
  if (store.FileBytes(named->View()) || store.List(folder->View(), scratch)) {
    return TestDiskMaking::kPresent;
  }
  const std::optional<TextLine> unfinished = UnfinishedPath(named->View());
  if (!unfinished) {
    return TestDiskMaking::kFailed;
  }
  const bool written = store.OpenTarget(unfinished->View()) && WriteZeros(store);
  const bool closed = store.CloseCopy();
  if (written && closed && store.Replace(unfinished->View(), named->View())) {
    return TestDiskMaking::kMade;
  }
  static_cast<void>(store.Remove(unfinished->View()));
  return TestDiskMaking::kFailed;
}

}  // namespace prvsly::admin
