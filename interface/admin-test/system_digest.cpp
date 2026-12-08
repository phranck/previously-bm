/**
 * @file system_digest.cpp
 * @brief The SHA-1 of a system's fetched disk: see `system_digest.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-test/system_digest.hpp"

#include "core/memory/heap_array.hpp"
#include "interface/admin-disks/card_layout.hpp"

#include <optional>
#include <span>

namespace prvsly::admin {

namespace {

/**
 * @brief Hashes the copy's open source to its end.
 * @param store The machine, whose source is open.
 * @param disk_bytes The size the source was opened with.
 * @param yield What is called after each read; `nullptr` for nothing.
 * @return The digest, or `kFailed` for a read the card failed, a source that ends before @p disk_bytes, and no memory for the reads.
 */
SystemDigest HashSource(DiskStore &store, std::uint64_t disk_bytes, DigestYield yield) {
  HeapArray<char> buffer;
  if (!buffer.Allocate(kDigestReadBytes)) {
    return {};
  }
  crypto::Sha1 hash;
  std::uint64_t read = 0;
  for (;;) {
    const std::optional<std::size_t> count = store.ReadSource(buffer.Span());
    if (!count) {
      return {};
    }
    if (*count == 0) {
      break;
    }
    const auto *bytes = reinterpret_cast<const std::uint8_t *>(buffer.Span().data());  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the store reads into chars, and the card's bytes are hashed as they lie
    hash.Update(std::span<const std::uint8_t>(bytes, *count));
    read += *count;
    if (yield != nullptr) {
      yield();
    }
  }
  if (read != disk_bytes) {
    return {};
  }
  return {.outcome = DigestOutcome::kRead, .digest = hash.Finish()};
}

}  // namespace

SystemDigest DigestSystemDisk(DiskStore &store, const KnownSystem &system, DigestYield yield) {
  const std::optional<TextLine> path = NamedDiskPath(system);
  if (!path || !store.FileBytes(path->View())) {
    return {.outcome = DigestOutcome::kAbsent};
  }
  const std::optional<std::uint64_t> disk_bytes = store.OpenSource(path->View());
  const SystemDigest digest = disk_bytes ? HashSource(store, *disk_bytes, yield) : SystemDigest{};
  static_cast<void>(store.CloseCopy());  // nothing was written, so the close has nothing to report
  return digest;
}

}  // namespace prvsly::admin
