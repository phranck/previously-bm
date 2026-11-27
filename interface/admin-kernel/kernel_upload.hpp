/**
 * @file kernel_upload.hpp
 * @brief A kernel on its way to the card: the body of one request, taken as it arrives and handed to the store in large blocks.
 *
 * The kernel is the body of `POST /api/kernel` (`KernelRoutes`), some
 * megabytes, so the connection gives it to the upload in the pieces the
 * socket hands over (`BodySink`). The upload gathers them into blocks of
 * `kKernelBlockBytes`, so the card is written in large blocks whatever size
 * the pieces have, and puts the kernel in place once the body is whole. It
 * takes one kernel at a time. A connection that ends before the body is whole
 * drops the kernel, and the one in place stays. Pure, so
 * `kernel_upload_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_KERNEL_KERNEL_UPLOAD_HPP_
#define PRVSLY_INTERFACE_ADMIN_KERNEL_KERNEL_UPLOAD_HPP_

#include "interface/admin-frame/answer.hpp"
#include "interface/admin-frame/body_sink.hpp"
#include "interface/admin-kernel/kernel_store.hpp"

#include <array>
#include <cstddef>
#include <span>
#include <string_view>

namespace prvsly::admin {

/// The largest kernel a Pi takes: `33554432` bytes, 32 MiB, several times the size of a kernel of today.
inline constexpr std::size_t kKernelBytesMax = std::size_t{32} * 1024 * 1024;

/// The bytes the upload gathers before it hands them to the store: `65536`, 64 KiB, so the card takes the kernel in large writes rather than in the pieces of about one network packet the socket hands over.
inline constexpr std::size_t kKernelBlockBytes = std::size_t{64} * 1024;

/// The reason of a kernel the card could not keep: `"kernel.upload-not-kept"`, answered `503`; the kernel in place stays.
inline constexpr std::string_view kReasonKernelNotKept = "kernel.upload-not-kept";

/** @brief A kernel on its way, as the sink of the request whose body it is. */
class KernelUpload final : public BodySink {
public:
  /**
   * @brief An upload with nothing begun.
   * @param store Where the kernel is kept; it outlives the upload.
   */
  explicit KernelUpload(KernelStore &store) : m_pStore(&store) {}

  /**
   * @brief Whether a kernel is begun and its body not whole yet.
   * @return `true` from `Begin()` until `Finish()` or `Abandon()`; `false` by default.
   */
  [[nodiscard]] bool Busy() const { return m_bBusy; }

  /**
   * @brief Begins a kernel, which the bytes `Take()` is given make up.
   * @return `false` if the store cannot begin one, and then nothing is begun; `true` otherwise. Call it only while not `Busy()`.
   */
  [[nodiscard]] bool Begin();

  /**
   * @brief Takes the next bytes of the kernel, and hands the store each block once it is full.
   * @param bytes The bytes; after a block the store could not keep, they are dropped, and `Finish()` says so.
   */
  void Take(std::span<const char> bytes) override;

  /**
   * @brief Hands the store the last block and puts the kernel in place.
   * @param answer Where the answer goes: `{"ok":true}` once the kernel is in place; `503` with `kReasonKernelNotKept` if the store could not keep it or put it in place, and then the store drops it.
   */
  void Finish(Answer &answer) override;

  /** @brief Drops the kernel begun (`KernelStore::Discard()`); the kernel in place stays. */
  void Abandon() override;

private:
  /**
   * @brief Hands the store the bytes gathered so far, if the store has kept every block before them.
   * @return `false` once the store could not keep a block; `true` otherwise.
   */
  bool Flush();

  KernelStore *m_pStore;                            ///< Where the kernel is kept; never null.
  std::array<char, kKernelBlockBytes> m_Block{};    ///< The bytes gathered for the next block; zeros at the start.
  std::size_t m_nBlock = 0;                         ///< How many of them there are, from `0` to `kKernelBlockBytes`; `0` by default.
  bool m_bBusy = false;                             ///< What `Busy()` answers; `false` by default.
  bool m_bFailed = false;                           ///< Whether the store could not keep a block of the kernel begun; `false` by default.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_KERNEL_KERNEL_UPLOAD_HPP_
