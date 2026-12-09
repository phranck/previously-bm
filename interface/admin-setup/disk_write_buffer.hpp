/**
 * @file disk_write_buffer.hpp
 * @brief An unpacked disk's bytes gathered in memory and handed to the card in large writes.
 *
 * The decoder hands its bytes over in whatever pieces it produced them, and
 * the first piece starts wherever the disk starts in its block. The buffer
 * gathers them and hands its writer `kDiskWriteBytes` at a time, so every
 * write but the last starts and ends on one of the card's clusters (a file
 * on the card starts on one) and the card takes writes of a size that costs
 * it little of its speed and holds it only briefly. `Flush()`
 * hands over what is left once the disk is whole.
 *
 * Pure apart from the writer, so `disk_write_buffer_test.cpp` tests it on the
 * host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_SETUP_DISK_WRITE_BUFFER_HPP_
#define PRVSLY_INTERFACE_ADMIN_SETUP_DISK_WRITE_BUFFER_HPP_

#include "core/memory/heap_array.hpp"
#include "interface/admin-setup/disk_unpacker.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly::admin {

/// The bytes of one of the card's clusters: `32768`, 32 KiB, as the release's card image is formatted (`CLUSTER_SECTORS` in `scripts/build/card_image.py`, 64 sectors a cluster).
inline constexpr std::size_t kCardClusterBytes = std::size_t{32} * 1024;

/// The bytes the buffer hands the card in one write: `65536`, 64 KiB, 2 of the card's clusters. Each card call of core 0 holds the card until it returns, and every other card call, the admin's among them, waits for it, so the admin answers about as fast as it does with 32 KiB writes. A write costs a card some 2 to 3 ms besides its bytes, so next500's card takes 64 KiB in about 11 ms at 5.8 MB/s and next4's in about 14 ms at 4.7 MB/s, where 32 KiB reach 4.5 and 4.1 MB/s.
inline constexpr std::size_t kDiskWriteBytes = kCardClusterBytes * 2;

static_assert(kDiskWriteBytes % kCardClusterBytes == 0, "every write but the last ends on a cluster");

/** @brief Gathers a disk's bytes and hands them to a writer `kDiskWriteBytes` at a time. */
class DiskWriteBuffer {
public:
  /**
   * @brief Takes the memory the bytes gather in.
   * @return `true` once it is there; `false` without the memory, and then nothing can be added.
   */
  [[nodiscard]] bool Begin();

  /** @brief Frees the memory, and drops what it held. */
  void End();

  /**
   * @brief Adds bytes, and hands every full buffer to the writer.
   * @param bytes The disk's next bytes, any number.
   * @param writer Where full buffers go.
   * @return `true` once the bytes are held or written; `false` if the writer refused a buffer, or before `Begin()` with bytes to add.
   */
  [[nodiscard]] bool Add(std::span<const std::uint8_t> bytes, DiskWriter &writer);

  /**
   * @brief Hands what is held to the writer, if anything is.
   * @param writer Where it goes.
   * @return `true` once it is written, also where nothing was held; `false` if the writer refused it.
   */
  [[nodiscard]] bool Flush(DiskWriter &writer);

  /**
   * @brief The bytes held, not handed over yet.
   * @return From `0` to `kDiskWriteBytes - 1`.
   */
  [[nodiscard]] std::size_t Held() const { return m_nHeld; }

private:
  HeapArray<std::uint8_t> m_Buffer;  ///< Where the bytes gather, `kDiskWriteBytes` of them once begun; empty at the start.
  std::size_t m_nHeld = 0;           ///< How many it holds; `0` at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_SETUP_DISK_WRITE_BUFFER_HPP_
