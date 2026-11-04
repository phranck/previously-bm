/**
 * @file memory_kernel_store.hpp
 * @brief A place for a kernel that keeps it in memory and counts what it is asked, for the tests of the upload and of the routes.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_KERNEL_MEMORY_KERNEL_STORE_HPP_
#define PRVSLY_INTERFACE_ADMIN_KERNEL_MEMORY_KERNEL_STORE_HPP_

#include "interface/admin-kernel/kernel_store.hpp"

#include <span>
#include <string>

namespace prvsly::admin {

/** @brief A kernel store in memory. */
class MemoryKernelStore final : public KernelStore {
public:
  bool begin_fails = false;   ///< Whether `Begin()` refuses; `false` by default.
  bool append_fails = false;  ///< Whether `Append()` refuses; `false` by default.
  bool commit_fails = false;  ///< Whether `Commit()` refuses; `false` by default.
  std::string kept;           ///< The pieces kept since the last `Begin()`; empty by default.
  std::string placed;         ///< The kernel `Commit()` put in place; empty by default.
  int begins = 0;             ///< How often `Begin()` was called; `0` by default.
  int commits = 0;            ///< How often `Commit()` was called; `0` by default.
  int discards = 0;           ///< How often `Discard()` was called; `0` by default.

  /**
   * @brief Starts a kernel.
   * @return `false` if `begin_fails`; otherwise `true`, with `kept` empty.
   */
  bool Begin() override {
    ++begins;
    kept.clear();
    return !begin_fails;
  }

  /**
   * @brief Keeps a piece.
   * @param bytes The piece.
   * @return `false` if `append_fails`; otherwise `true`, with the piece added to `kept`.
   */
  bool Append(std::span<const char> bytes) override {
    if (append_fails) {
      return false;
    }
    kept.append(bytes.data(), bytes.size());
    return true;
  }

  /**
   * @brief Puts the kernel in place.
   * @return `false` if `commit_fails`; otherwise `true`, with `placed` set to `kept`.
   */
  bool Commit() override {
    ++commits;
    if (commit_fails) {
      return false;
    }
    placed = kept;
    return true;
  }

  /** @brief Drops the kernel begun: `kept` is empty afterwards. */
  void Discard() override {
    ++discards;
    kept.clear();
  }
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_KERNEL_MEMORY_KERNEL_STORE_HPP_
