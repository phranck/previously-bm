/**
 * @file system_digest.hpp
 * @brief The SHA-1 of the disk a fetch of a system wrote, read back from the card, so a device check compares it with the disk the archive was made from.
 *
 * Only a test build reads it (`GET /api/test/system-digest` in
 * `test_routes.hpp`). The disk is read through the disk routes' store, the
 * copy's source, `kDigestReadBytes` at a time, so `system_digest_test.cpp`
 * tests it on the host with the store in memory.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_TEST_SYSTEM_DIGEST_HPP_
#define PRVSLY_INTERFACE_ADMIN_TEST_SYSTEM_DIGEST_HPP_

#include "interface/admin-crypto/sha1.hpp"
#include "interface/admin-disks/disk_store.hpp"
#include "interface/admin-disks/known_systems.hpp"

#include <cstddef>
#include <cstdint>

namespace prvsly::admin {

/// The bytes read from the card at a time: `1048576`, 1 MiB, so two gigabytes take two thousand reads and the reader yields between them.
inline constexpr std::size_t kDigestReadBytes = std::size_t{1024} * 1024;

/** @brief What came of reading a system's disk back. */
enum class DigestOutcome : std::uint8_t {
  kRead,    ///< The whole disk was read, and the digest is its SHA-1.
  kAbsent,  ///< The card holds no disk under the system's own name, `/disks/<identifier>.dd`.
  kFailed,  ///< The card failed a read, the disk ended before its size, or there was no memory to read it into; the default.
};

/** @brief The SHA-1 of a system's disk, or why there is none. */
struct SystemDigest {
  DigestOutcome outcome = DigestOutcome::kFailed;  ///< What came of the reading; `kFailed` by default.
  crypto::Sha1Digest digest{};                     ///< The disk's SHA-1 with `DigestOutcome::kRead`; all `0` by default and otherwise.
};

/// What the reading calls between two reads, so the scheduler's other tasks run: `CScheduler::Yield()` on the Pi.
using DigestYield = void (*)();

/**
 * @brief Reads the disk a fetch of a system wrote, `NamedDiskPath()`, whole, and hashes it.
 *
 * It opens the disk as the copy's source and closes the copy at its end, so
 * the caller asks for it only while no copy and no fetch writes, as a check
 * does once its fetch is done.
 *
 * @param store The machine.
 * @param system The system.
 * @param yield What is called after each read; `nullptr` for nothing.
 * @return The digest, or why there is none.
 */
[[nodiscard]] SystemDigest DigestSystemDisk(DiskStore &store, const KnownSystem &system, DigestYield yield);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_TEST_SYSTEM_DIGEST_HPP_
