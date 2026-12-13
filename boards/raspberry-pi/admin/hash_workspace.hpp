/**
 * @file hash_workspace.hpp
 * @brief The working memory of the password hash, taken from the heap once.
 *
 * The hash needs `admin::PasswordWorkspaceBytes()` bytes, 16 MiB, which hold
 * an scrypt hash as much as the check of a yescrypt line. The heap is
 * the emulator's too, so a heap without that room is an answer here and not a
 * crash: the workspace is empty then, and the admin runs without a password to
 * check (`PiAdmin`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_HASH_WORKSPACE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_HASH_WORKSPACE_HPP_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

namespace prvsly {

/** @brief The memory the password hash works in. */
class HashWorkspace {
public:
  /** @brief Takes the memory from the heap; if the heap has no room, `Bytes()` is empty. */
  HashWorkspace();

  /**
   * @brief The memory.
   * @return `admin::PasswordWorkspaceBytes()` bytes of any contents; empty if the heap had no room.
   */
  [[nodiscard]] std::span<std::uint8_t> Bytes() const { return {m_pBytes.get(), m_nBytes}; }

private:
  std::size_t m_nBytes = 0;                      ///< The size of the memory taken; `0` if the heap had no room.
  std::unique_ptr<std::uint8_t[]> m_pBytes;      ///< The memory; null if the heap had no room. // NOLINT(cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays): a block of bytes whose size is known only at run time, which no `std::array` can hold
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_HASH_WORKSPACE_HPP_
