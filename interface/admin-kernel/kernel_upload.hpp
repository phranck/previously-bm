/**
 * @file kernel_upload.hpp
 * @brief A kernel sent as the body of one request, taken as it arrives and handed on to the kernel on its way to the card.
 *
 * The kernel is the body of `POST /api/kernel` (`KernelRoutes`), some
 * megabytes, so the connection gives it to the upload in the pieces the
 * socket hands over (`BodySink`). The upload hands them to `KernelBlocks`,
 * which the download of a release shares, and answers once the body is
 * whole. A connection that ends before the body is whole drops the kernel,
 * and the one in place stays. Pure, so `kernel_upload_test.cpp` tests it on
 * the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_KERNEL_KERNEL_UPLOAD_HPP_
#define PRVSLY_INTERFACE_ADMIN_KERNEL_KERNEL_UPLOAD_HPP_

#include "interface/admin-frame/answer.hpp"
#include "interface/admin-frame/body_sink.hpp"
#include "interface/admin-kernel/kernel_blocks.hpp"

#include <span>
#include <string_view>

namespace prvsly::admin {

/// The reason of a kernel the card could not keep: `"kernel.upload-not-kept"`, answered `503`; the kernel in place stays.
inline constexpr std::string_view kReasonKernelNotKept = "kernel.upload-not-kept";

/** @brief A kernel on its way, as the sink of the request whose body it is. */
class KernelUpload final : public BodySink {
public:
  /**
   * @brief An upload with nothing begun.
   * @param blocks The kernel on its way to the card, which the download of a release shares; it outlives the upload.
   */
  explicit KernelUpload(KernelBlocks &blocks) : m_pBlocks(&blocks) {}

  /**
   * @brief Whether a kernel is on its way, sent this way or downloaded.
   * @return `KernelBlocks::Busy()`.
   */
  [[nodiscard]] bool Busy() const { return m_pBlocks->Busy(); }

  /**
   * @brief Begins a kernel, which the bytes `Take()` is given make up.
   * @return `KernelBlocks::Begin()`. Call it only while not `Busy()`.
   */
  [[nodiscard]] bool Begin() { return m_pBlocks->Begin(); }

  /**
   * @brief Takes the next bytes of the kernel (`KernelBlocks::Take()`).
   * @param bytes The bytes.
   */
  void Take(std::span<const char> bytes) override { m_pBlocks->Take(bytes); }

  /**
   * @brief Puts the kernel in place (`KernelBlocks::Finish()`).
   * @param answer Where the answer goes: `{"ok":true}` once the kernel is in place; `503` with `kReasonKernelNotKept` if the store could not keep it or put it in place, and then the store drops it.
   */
  void Finish(Answer &answer) override;

  /** @brief Drops the kernel begun (`KernelBlocks::Abandon()`); the kernel in place stays. */
  void Abandon() override { m_pBlocks->Abandon(); }

private:
  KernelBlocks *m_pBlocks;  ///< The kernel on its way; never null.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_KERNEL_KERNEL_UPLOAD_HPP_
