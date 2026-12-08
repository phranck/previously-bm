/**
 * @file system_digest_test.cpp
 * @brief Tests the SHA-1 of a system's fetched disk (`system_digest.hpp`): a disk of several reads hashes to the SHA-1 of its bytes, a missing or short disk has none, and the copy is closed after it.
 *
 * The card is `MemoryDiskStore`. The route that asks for the digest is tested
 * in `test_routes_test.cpp` with a machine that only records what it was asked.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/allocation_failure.hpp"
#include "core/testing/check.hpp"
#include "interface/admin-crypto/sha1.hpp"
#include "interface/admin-disks/known_systems.hpp"
#include "interface/admin-disks/memory_disk_store.hpp"
#include "interface/admin-test/system_digest.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::DigestOutcome;
using prvsly::admin::DigestSystemDisk;
using prvsly::admin::KnownSystem;
using prvsly::admin::MemoryDiskStore;
using prvsly::admin::SystemDigest;
using prvsly::test::Check;

constexpr const char *kName = "system digest";
/// The system the tests read: `kKnownSystems`' first, NeXTSTEP 2.2.
const KnownSystem &kSystem = prvsly::admin::kKnownSystems.front();
/// Where a fetch of `kSystem` puts its disk: `/disks/nextstep-2.2.dd`.
constexpr std::string_view kFetchedDisk = "/disks/nextstep-2.2.dd";
/// The reads a test disk takes: `2`, and a part of a third.
constexpr std::size_t kWholeReads = 2;
/// The bytes past the whole reads: `12345`.
constexpr std::size_t kPartBytes = 12345;
/// The number of byte values a pattern byte runs through: `251`, a prime, so no read of the disk repeats another.
constexpr std::size_t kPatternPeriod = 251;

/** @brief Counts the calls between two reads. */
unsigned g_Yields = 0;

/** @brief Counts a yield. */
void CountYield() { ++g_Yields; }

/**
 * @brief A disk of several reads whose bytes differ from read to read.
 * @return Its bytes.
 */
std::string TestDisk() {
  std::string bytes(prvsly::admin::kDigestReadBytes * kWholeReads + kPartBytes, '\0');
  for (std::size_t offset = 0; offset < bytes.size(); ++offset) {
    bytes.at(offset) = static_cast<char>(offset % kPatternPeriod);
  }
  return bytes;
}

/**
 * @brief The SHA-1 of bytes, hashed in one piece.
 * @param bytes The bytes.
 * @return Their digest.
 */
prvsly::crypto::Sha1Digest DigestOf(std::string_view bytes) {
  prvsly::crypto::Sha1 hash;
  const auto *data = reinterpret_cast<const std::uint8_t *>(bytes.data());  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the test's bytes are hashed as they lie
  hash.Update(std::span<const std::uint8_t>(data, bytes.size()));
  return hash.Finish();
}

void TestTheDiskIsHashed() {
  MemoryDiskStore store;
  const std::string disk = TestDisk();
  store.Put(kFetchedDisk, disk);
  g_Yields = 0;
  const SystemDigest digest = DigestSystemDisk(store, kSystem, CountYield);
  Check(digest.outcome == DigestOutcome::kRead && digest.digest == DigestOf(disk), kName, "the disk read in several pieces hashes to the SHA-1 of its bytes");
  Check(g_Yields == kWholeReads + 1, kName, "the reader yields after each read");
  Check(store.OpenTarget("/disks/other.dd") && store.WriteTarget(std::span<const char>(disk.data(), 1)) && store.CloseCopy(), kName, "the copy is free afterwards");
}

void TestNoDiskIsAbsent() {
  MemoryDiskStore store;
  store.Put("/disks/mine.dd", "disk");
  Check(DigestSystemDisk(store, kSystem, nullptr).outcome == DigestOutcome::kAbsent, kName, "a card without the fetched disk has no digest of it");
}

void TestAShortDiskFails() {
  MemoryDiskStore store;
  store.Put(kFetchedDisk, "disk");
  store.declared_bytes.insert_or_assign(std::string(kFetchedDisk), prvsly::admin::kDigestReadBytes);
  Check(DigestSystemDisk(store, kSystem, nullptr).outcome == DigestOutcome::kFailed, kName, "a disk that ends before its size has no digest");
}

void TestNoMemoryFails() {
  MemoryDiskStore store;
  store.Put(kFetchedDisk, "disk");
  prvsly::test::SetAllocationFailure(true);
  const DigestOutcome outcome = DigestSystemDisk(store, kSystem, nullptr).outcome;
  prvsly::test::SetAllocationFailure(false);
  Check(outcome == DigestOutcome::kFailed, kName, "a disk with no memory to read it into has no digest");
  Check(store.OpenTarget("/disks/other.dd") && store.CloseCopy(), kName, "and the copy is free afterwards");
}

}  // namespace

int main() {
  TestTheDiskIsHashed();
  TestNoDiskIsAbsent();
  TestAShortDiskFails();
  TestNoMemoryFails();
  return prvsly::test::Finish();
}
