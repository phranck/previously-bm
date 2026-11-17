/**
 * @file kernel_store.hpp
 * @brief Where an uploaded kernel is kept while it arrives, and how it takes the place of the running one.
 *
 * The owner, or the test loop, puts a new kernel on a Pi as the body of one
 * request (`KernelRoutes`), which the upload hands over in blocks
 * (`KernelUpload`). The store is the Pi's side of that: a file on the card
 * that grows with each block, and the step that puts it where the firmware
 * loads its kernel from (`PutKernelInPlace()` in `kernel_place.hpp`).
 * The routes know nothing of the card, so `kernel_upload_test.cpp` and
 * `kernel_routes_test.cpp` test them with a store in memory.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_KERNEL_KERNEL_STORE_HPP_
#define PRVSLY_INTERFACE_ADMIN_KERNEL_KERNEL_STORE_HPP_

#include <span>

namespace prvsly::admin {

/** @brief The place a kernel is kept while it arrives. */
class KernelStore {
public:
  KernelStore() = default;
  KernelStore(const KernelStore &) = delete;
  KernelStore &operator=(const KernelStore &) = delete;
  KernelStore(KernelStore &&) = delete;
  KernelStore &operator=(KernelStore &&) = delete;
  virtual ~KernelStore() = default;

  /**
   * @brief Starts a new kernel, dropping what an earlier start kept.
   * @return `true` once an empty kernel is ready to take blocks; `false` if the store cannot be written.
   */
  [[nodiscard]] virtual bool Begin() = 0;

  /**
   * @brief Adds the next block to the kernel begun.
   * @param bytes The block, any size.
   * @return `true` once all of it is kept; `false` if not, which leaves the kernel unusable until the next `Begin()`.
   */
  [[nodiscard]] virtual bool Append(std::span<const char> bytes) = 0;

  /**
   * @brief Ends the kernel and puts it where the firmware loads it from, in place of the one there.
   * @return `true` once the new kernel is in place; `false` if not, and then the kernel that was there stays.
   */
  [[nodiscard]] virtual bool Commit() = 0;

  /** @brief Drops the kernel begun, if there is one; the kernel in place stays. */
  virtual void Discard() = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_KERNEL_KERNEL_STORE_HPP_
