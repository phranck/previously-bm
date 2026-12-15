/**
 * @file kernel_blocks.hpp
 * @brief The one kernel on its way to the card, whoever sends it: taken in pieces of any size and handed to the store in large blocks.
 *
 * A kernel arrives in two ways: as the body of `POST /api/kernel`
 * (`KernelUpload`), and as the download of a release
 * (`interface/admin-update/release_update.hpp`). Both hand it over here in
 * the pieces they get, the socket's or the download's, which gathers them
 * into blocks of `kKernelBlockBytes`, so the card is written in large blocks
 * whatever size the pieces have, and puts the kernel in place once it is
 * whole. The two share one, so the store takes one kernel at a time: while
 * one is `Busy()`, the other is refused. A kernel that is not finished is
 * dropped, and the one in place stays. Pure, so `kernel_upload_test.cpp`
 * tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_KERNEL_KERNEL_BLOCKS_HPP_
#define PRVSLY_INTERFACE_ADMIN_KERNEL_KERNEL_BLOCKS_HPP_

#include "interface/admin-kernel/kernel_store.hpp"

#include <array>
#include <cstddef>
#include <span>

namespace prvsly::admin {

/// The largest kernel a Pi takes: `33554432` bytes, 32 MiB, several times the size of a kernel of today.
inline constexpr std::size_t kKernelBytesMax = std::size_t{32} * 1024 * 1024;

/// The bytes gathered before they go to the store: `65536`, 64 KiB, so the card takes the kernel in large writes rather than in the pieces of about one network packet the socket hands over.
inline constexpr std::size_t kKernelBlockBytes = std::size_t{64} * 1024;

/** @brief The kernel on its way to the store. */
class KernelBlocks {
public:
  /**
   * @brief Nothing begun.
   * @param store Where the kernel is kept; it outlives this.
   */
  explicit KernelBlocks(KernelStore &store) : m_pStore(&store) {}

  /**
   * @brief Whether a kernel is begun and not finished yet.
   * @return `true` from `Begin()` until `Finish()` or `Abandon()`; `false` by default.
   */
  [[nodiscard]] bool Busy() const { return m_bBusy || m_trial; }

  /// @brief Reserve the shared upload slot while a complete boot set is staged. @param active Whether reserved.
  void HoldTrial(bool active) { m_trial = active; }

  /**
   * @brief Begins a kernel, which the bytes `Take()` is given make up.
   * @return `false` if the store cannot begin one, and then nothing is begun; `true` otherwise. Call it only while not `Busy()`.
   */
  [[nodiscard]] bool Begin();

  /**
   * @brief Takes the next bytes of the kernel, and hands the store each block once it is full.
   * @param bytes The bytes; after a block the store could not keep, they are dropped, and `Finish()` says so.
   */
  void Take(std::span<const char> bytes);

  /**
   * @brief Hands the store the last block and puts the kernel in place.
   * @return `true` once the kernel is in place; `false` if the store could not keep it or put it in place, and then the store drops it and the kernel that was in place stays.
   */
  [[nodiscard]] bool Finish();

  /** @brief Drops the kernel begun (`KernelStore::Discard()`); the kernel in place stays. */
  void Abandon();

private:
  /**
   * @brief Hands the store the bytes gathered so far, if the store has kept every block before them.
   * @return `false` once the store could not keep a block; `true` otherwise.
   */
  bool Flush();

  KernelStore *m_pStore;                          ///< Where the kernel is kept; never null.
  std::array<char, kKernelBlockBytes> m_Block{};  ///< The bytes gathered for the next block; zeros at the start.
  std::size_t m_nBlock = 0;                       ///< How many of them there are, from `0` to `kKernelBlockBytes`; `0` by default.
  bool m_trial = false;  ///< A firmware trial owns the upload slot through restart.
  bool m_bBusy = false;                           ///< What `Busy()` answers; `false` by default.
  bool m_bFailed = false;                         ///< Whether the store could not keep a block of the kernel begun; `false` by default.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_KERNEL_KERNEL_BLOCKS_HPP_
