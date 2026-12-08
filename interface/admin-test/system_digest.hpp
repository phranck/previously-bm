/**
 * @file system_digest.hpp
 * @brief The SHA-1 of the disk a fetch of a system wrote, read back from the card a part at a time, so a device check compares it with the disk the archive was made from.
 *
 * Only a test build reads it (`GET /api/test/system-digest` in
 * `test_routes.hpp`). Each ask reads at most `kDigestBytesPerAsk` further,
 * `kDigestReadBytes` at a time, so the admin answers other requests between
 * two asks. The disk is read through the disk routes' store, the copy's
 * source, so `system_digest_test.cpp` tests it on the host with the store in
 * memory.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_TEST_SYSTEM_DIGEST_HPP_
#define PRVSLY_INTERFACE_ADMIN_TEST_SYSTEM_DIGEST_HPP_

#include "core/memory/heap_array.hpp"
#include "interface/admin-crypto/sha1.hpp"
#include "interface/admin-disks/disk_store.hpp"
#include "interface/admin-disks/known_systems.hpp"

#include <cstddef>
#include <cstdint>

namespace prvsly::admin {

/// The bytes read from the card at a time: `262144`, 256 KiB, as the unpacking reads (`kUnpackReadBytes`); the reader yields after each.
inline constexpr std::size_t kDigestReadBytes = std::size_t{256} * 1024;

/// The most bytes one ask reads: `1048576`, 1 MiB, four reads. A Pi 500 reads its card at some 12 MB/s, so an ask holds the admin for under 0.1 s, and two gigabytes take some nineteen hundred asks.
inline constexpr std::size_t kDigestBytesPerAsk = kDigestReadBytes * 4;

/** @brief Where the reading of a system's disk stands after an ask. */
enum class DigestOutcome : std::uint8_t {
  kRead,     ///< The whole disk was read, and the digest is its SHA-1.
  kReading,  ///< Part of the disk was read; the next ask goes on from `SystemDigest::read`.
  kAbsent,   ///< The card holds no disk under the system's own name, `/disks/<identifier>.dd`.
  kElsewhere,  ///< The ask goes on from another place than where the reading stands, and nothing was read.
  kFailed,   ///< The card failed a read, the disk ended before its size, or there was no memory to read it into; the default.
};

/** @brief What an ask of a system's digest answers. */
struct SystemDigest {
  DigestOutcome outcome = DigestOutcome::kFailed;  ///< Where the reading stands; `kFailed` by default.
  crypto::Sha1Digest digest{};                     ///< The disk's SHA-1 with `DigestOutcome::kRead`; all `0` by default and otherwise.
  std::uint64_t read = 0;                          ///< The disk's bytes read so far; `0` by default.
  std::uint64_t of = 0;                            ///< The disk's size; `0` by default and where it is not known.
};

/// What the reading calls between two reads, so the scheduler's other tasks run: `CScheduler::Yield()` on the Pi.
using DigestYield = void (*)();

/** @brief Reads one system's disk back a part at a time and hashes it. */
class DiskDigester {
public:
  /**
   * @brief Reads the disk a fetch of a system wrote, `NamedDiskPath()`, on from a place, at most `kDigestBytesPerAsk`.
   *
   * An ask from `0` starts the reading anew, and one from where the reading of
   * the same system stands goes on. The disk is the copy's source until the
   * reading ends, so the caller asks only while no copy and no fetch runs, as
   * a check does once its fetch is done.
   *
   * @param store The machine.
   * @param system The system.
   * @param from Where the ask goes on from: `0`, or `SystemDigest::read` of the ask before.
   * @param yield What is called after each read; `nullptr` for nothing.
   * @return Where the reading stands, with the digest once the whole disk is read.
   */
  [[nodiscard]] SystemDigest Ask(DiskStore &store, const KnownSystem &system, std::uint64_t from, DigestYield yield);

private:
  /**
   * @brief Opens the disk and starts the hash.
   * @param store The machine.
   * @param system The system.
   * @return `kReading` once it is open; `kAbsent` or `kFailed` otherwise.
   */
  DigestOutcome Begin(DiskStore &store, const KnownSystem &system);

  /**
   * @brief Closes the copy's source and frees the buffer.
   * @param store The machine.
   */
  void End(DiskStore &store);

  const KnownSystem *m_pSystem = nullptr;  ///< The system whose disk is read; `nullptr` while none is.
  bool m_bOpen = false;                    ///< Whether the copy's source was opened and is not closed again; `false` at the start.
  crypto::Sha1 m_Hash;                     ///< The hash of the bytes read; empty at the start.
  HeapArray<char> m_Buffer;                ///< Where a read goes; empty while no disk is open.
  std::uint64_t m_nRead = 0;               ///< The disk's bytes read; `0` at the start.
  std::uint64_t m_nBytes = 0;              ///< The disk's size; `0` at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_TEST_SYSTEM_DIGEST_HPP_
