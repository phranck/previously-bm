/**
 * @file system_digest_test.cpp
 * @brief Tests the SHA-1 of a system's fetched disk (`system_digest.hpp`): a disk of several asks hashes to the SHA-1 of its bytes, an ask from elsewhere reads nothing, a missing or short disk has none, and the copy is closed after it.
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
using prvsly::admin::DiskDigester;
using prvsly::admin::kDigestBytesPerAsk;
using prvsly::admin::kDigestReadBytes;
using prvsly::admin::KnownSystem;
using prvsly::admin::MemoryDiskStore;
using prvsly::admin::SystemDigest;
using prvsly::test::Check;

constexpr const char *kName = "system digest";
/// The system the tests read: `kKnownSystems`' first, NeXTSTEP 2.2.
const KnownSystem &kSystem = prvsly::admin::kKnownSystems.front();
/// Another system, whose reading is not the first's.
const KnownSystem &kOtherSystem = prvsly::admin::kKnownSystems.at(1);
/// Where a fetch of `kSystem` puts its disk: `/disks/nextstep-2.2.dd`.
constexpr std::string_view kFetchedDisk = "/disks/nextstep-2.2.dd";
/// The whole asks a test disk takes: `2`, and a part of a third.
constexpr std::size_t kWholeAsks = 2;
/// The bytes past the whole asks: `12345`.
constexpr std::size_t kPartBytes = 12345;
/// The number of byte values a pattern byte runs through: `251`, a prime, so no read of the disk repeats another.
constexpr std::size_t kPatternPeriod = 251;

/** @brief Counts the calls between two reads. */
unsigned g_Yields = 0;

/** @brief Counts a yield. */
void CountYield() { ++g_Yields; }

/**
 * @brief A disk of several asks whose bytes differ from read to read.
 * @return Its bytes.
 */
std::string TestDisk() {
  std::string bytes(kDigestBytesPerAsk * kWholeAsks + kPartBytes, '\0');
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

/**
 * @brief Whether the copy is free: a target opens, takes a byte and closes.
 * @param store The machine.
 * @return `true` if it is.
 */
bool CopyFree(MemoryDiskStore &store) { return store.OpenTarget("/disks/other.dd") && store.WriteTarget(std::span<const char>("x", 1)) && store.CloseCopy(); }

void TestTheDiskIsHashedOverSeveralAsks() {
  MemoryDiskStore store;
  const std::string disk = TestDisk();
  store.Put(kFetchedDisk, disk);
  DiskDigester digester;
  g_Yields = 0;
  SystemDigest asked = digester.Ask(store, kSystem, 0, CountYield);
  Check(asked.outcome == DigestOutcome::kReading && asked.read == kDigestBytesPerAsk && asked.of == disk.size(), kName, "an ask reads at most its share and says how far it got");
  Check(g_Yields == kDigestBytesPerAsk / kDigestReadBytes, kName, "the reader yields after each read");
  Check(digester.Ask(store, kSystem, 1, nullptr).outcome == DigestOutcome::kElsewhere, kName, "an ask from another place reads nothing");
  Check(digester.Ask(store, kOtherSystem, asked.read, nullptr).outcome == DigestOutcome::kElsewhere, kName, "nor does an ask of another system");
  unsigned asks = 1;
  while (asked.outcome == DigestOutcome::kReading) {
    asked = digester.Ask(store, kSystem, asked.read, nullptr);
    ++asks;
  }
  Check(asked.outcome == DigestOutcome::kRead && asked.digest == DigestOf(disk) && asked.read == disk.size(), kName, "the disk read in several asks hashes to the SHA-1 of its bytes");
  Check(asks == kWholeAsks + 1, kName, "the last ask reads the part left");
  Check(CopyFree(store), kName, "the copy is free afterwards");
  const SystemDigest anew = digester.Ask(store, kSystem, 0, nullptr);
  Check(anew.outcome == DigestOutcome::kReading && anew.read == kDigestBytesPerAsk, kName, "an ask from 0 reads the disk anew");
}

void TestNoDiskIsAbsent() {
  MemoryDiskStore store;
  store.Put("/disks/mine.dd", "disk");
  DiskDigester digester;
  Check(digester.Ask(store, kSystem, 0, nullptr).outcome == DigestOutcome::kAbsent, kName, "a card without the fetched disk has no digest of it");
}

void TestAShortDiskFails() {
  MemoryDiskStore store;
  store.Put(kFetchedDisk, "disk");
  store.declared_bytes.insert_or_assign(std::string(kFetchedDisk), kDigestReadBytes);
  DiskDigester digester;
  Check(digester.Ask(store, kSystem, 0, nullptr).outcome == DigestOutcome::kFailed, kName, "a disk that ends before its size has no digest");
  Check(CopyFree(store), kName, "and the copy is free afterwards");
}

void TestNoMemoryFails() {
  MemoryDiskStore store;
  store.Put(kFetchedDisk, "disk");
  DiskDigester digester;
  prvsly::test::SetAllocationFailure(true);
  const DigestOutcome outcome = digester.Ask(store, kSystem, 0, nullptr).outcome;
  prvsly::test::SetAllocationFailure(false);
  Check(outcome == DigestOutcome::kFailed, kName, "a disk with no memory to read it into has no digest");
  Check(CopyFree(store), kName, "and the copy is free afterwards");
}

}  // namespace

int main() {
  TestTheDiskIsHashedOverSeveralAsks();
  TestNoDiskIsAbsent();
  TestAShortDiskFails();
  TestNoMemoryFails();
  return prvsly::test::Finish();
}
