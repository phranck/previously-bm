/**
 * @file memory_password_file.hpp
 * @brief A password file kept in memory, for tests and the simulator.
 *
 * It behaves as the card's file does: it can be absent, unreadable, or hold a
 * line, and a replacement can fail. The setters make each of those happen.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_ACCESS_MEMORY_PASSWORD_FILE_HPP_
#define PRVSLY_INTERFACE_ADMIN_ACCESS_MEMORY_PASSWORD_FILE_HPP_

#include "interface/admin-access/password_file.hpp"
#include "interface/admin-access/stored_hash.hpp"

#include <algorithm>
#include <array>
#include <string_view>

namespace prvsly::admin {

/** @brief A password file in memory. */
class MemoryPasswordFile final : public PasswordFile {
public:
  /**
   * @brief Reads the file as set.
   * @param line Where the bytes go.
   * @return `kUnreadable` while `Unreadable()` is set, `kAbsent` if there is no
   *         file, otherwise `kPresent` with as many bytes as @p line holds.
   */
  [[nodiscard]] FileRead Read(std::span<char> line) override {
    if (m_bUnreadable) {
      return {.state = FileState::kUnreadable, .length = 0};
    }
    if (!m_bPresent) {
      return {};
    }
    const std::size_t length = std::min(m_nLength, line.size());
    std::copy_n(m_Text.begin(), length, line.begin());
    return {.state = FileState::kPresent, .length = length};
  }

  /**
   * @brief Replaces the file.
   * @param line The new content, at most `kPasswordLineBytesMax` bytes.
   * @return `false` while `FailingToReplace()` is set or if the line is too long; otherwise `true`.
   */
  [[nodiscard]] bool Replace(std::string_view line) override {
    if (m_bFailingToReplace || line.size() > m_Text.size()) {
      return false;
    }
    std::copy(line.begin(), line.end(), m_Text.begin());
    m_nLength = line.size();
    m_bPresent = true;
    return true;
  }

  /**
   * @brief Puts any content in the file, also one `Replace()` would refuse.
   * @param content The bytes, at most `kPasswordLineBytesMax`; more are cut.
   */
  void Put(std::string_view content) {
    m_nLength = std::min(content.size(), m_Text.size());
    std::copy_n(content.begin(), m_nLength, m_Text.begin());
    m_bPresent = true;
  }

  /** @brief Removes the file. */
  void Remove() { m_bPresent = false; }

  /**
   * @brief Makes reading fail or work again.
   * @param unreadable `true` for a file whose reading fails; `false`, the default, for one that reads.
   */
  void SetUnreadable(bool unreadable) { m_bUnreadable = unreadable; }

  /**
   * @brief Makes replacing fail or work again.
   * @param failing `true` for a file that cannot be replaced; `false`, the default, for one that can.
   */
  void SetFailingToReplace(bool failing) { m_bFailingToReplace = failing; }

  /**
   * @brief What the file holds.
   * @return The content; empty if there is no file.
   */
  [[nodiscard]] std::string_view Content() const { return m_bPresent ? std::string_view{m_Text.data(), m_nLength} : std::string_view{}; }

private:
  std::array<char, kPasswordLineBytesMax> m_Text{};  ///< The content.
  std::size_t m_nLength = 0;                         ///< The bytes of it that count; `0` by default.
  bool m_bPresent = false;                           ///< Whether there is a file; `false` by default.
  bool m_bUnreadable = false;                        ///< Whether reading fails; `false` by default.
  bool m_bFailingToReplace = false;                  ///< Whether replacing fails; `false` by default.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_ACCESS_MEMORY_PASSWORD_FILE_HPP_
