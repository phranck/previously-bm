/**
 * @file kernel_upload.hpp
 * @brief A kernel that arrives in pieces, each a request of its own: which pieces are taken, in which order, and when the kernel is whole.
 *
 * A request takes at most `kBodyBytesMax` bytes, a kernel is some megabytes,
 * so it is sent in pieces (`KernelRoutes`). A piece says where it belongs
 * (`offset`) and how long the whole kernel is (`total`). The first piece, at
 * `0`, starts the kernel afresh, so an upload that broke off is simply begun
 * again. Every other piece has to continue where the last one ended. A piece
 * sent again because its answer got lost is answered as taken. The last piece
 * puts the kernel in place. Pure, so `kernel_upload_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_KERNEL_KERNEL_UPLOAD_HPP_
#define PRVSLY_INTERFACE_ADMIN_KERNEL_KERNEL_UPLOAD_HPP_

#include "interface/admin-kernel/kernel_store.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly::admin {

/// The largest kernel a Pi takes: `33554432` bytes, 32 MiB, several times the size of a kernel of today.
inline constexpr std::size_t kKernelBytesMax = std::size_t{32} * 1024 * 1024;

/** @brief What came of a piece. */
enum class UploadResult : std::uint8_t {
  kStored,       ///< The piece is kept and more are to come; the default.
  kComplete,     ///< The piece was the last, and the kernel is in place.
  kBadRange,     ///< The piece or the length of the kernel is out of range: empty, past the end, or a kernel of no bytes or more than `kKernelBytesMax`.
  kOutOfOrder,   ///< The piece does not continue where the last one ended, and is no repeat of it; send the kernel again from `0`.
  kStoreFailed,  ///< The store could not keep the piece or the kernel; the upload is dropped.
};

/** @brief A kernel on its way. */
class KernelUpload {
public:
  /**
   * @brief An upload with nothing begun.
   * @param store Where the kernel is kept; it outlives the upload.
   */
  explicit KernelUpload(KernelStore &store) : m_pStore(&store) {}

  /**
   * @brief Takes a piece.
   * @param offset Where the piece belongs, from `0` to @p total; `0` begins the kernel afresh.
   * @param total The length of the whole kernel, from `1` to `kKernelBytesMax`; every piece of one upload says the same.
   * @param bytes The piece, not empty, ending no later than @p total.
   * @return What came of it; with a result other than `kStored` and `kComplete` nothing of the piece is kept.
   */
  [[nodiscard]] UploadResult Receive(std::size_t offset, std::size_t total, std::span<const char> bytes);

private:
  /** @brief Drops the upload: the store's kernel goes and the pieces seen so far count for nothing. */
  void Abandon();

  KernelStore *m_pStore;            ///< Where the kernel is kept; never null.
  bool m_bActive = false;           ///< Whether a kernel is begun and not yet whole; `false` by default.
  bool m_bHaveLast = false;         ///< Whether `m_nLastOffset` and `m_nLastLength` describe a piece kept; `false` by default.
  std::size_t m_nTotal = 0;         ///< The length of the kernel being sent, as the first piece said; `0` by default.
  std::size_t m_nNext = 0;          ///< Where the next piece has to begin: the bytes kept so far; `0` by default.
  std::size_t m_nLastOffset = 0;    ///< Where the last piece kept began; `0` by default.
  std::size_t m_nLastLength = 0;    ///< How long the last piece kept was; `0` by default.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_KERNEL_KERNEL_UPLOAD_HPP_
