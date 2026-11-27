/**
 * @file memory_starts_file.hpp
 * @brief A start counter file in memory, for the tests of the start guard and of the frame.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_MEMORY_STARTS_FILE_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_MEMORY_STARTS_FILE_HPP_

#include "interface/admin-frame/start_guard.hpp"

#include <array>
#include <string>
#include <string_view>

namespace prvsly::admin {

/** @brief A counter file in memory that keeps what was written. */
class MemoryStartsFile final : public StartsFile {
public:
  std::string written;   ///< The file's text; empty, as no file, at the start.
  bool refuses = false;  ///< Whether a write is refused, as a card that refuses one; `false` by default.

  /** @brief Replaces the file's text. @param text The new text. @return `false` if `refuses`. */
  bool Replace(std::string_view text) override {
    if (refuses) {
      return false;
    }
    written = std::string(text);
    return true;
  }

  /**
   * @brief The count the file holds, as the kernel reads it (`StartsRead()`).
   * @return The count; `0` while nothing was written, as without a file.
   */
  [[nodiscard]] unsigned Read() const { return StartsRead(written.empty() ? std::nullopt : std::optional<std::string_view>{written}); }

  /**
   * @brief Starts the machine as the kernel does: reads the count, decides, and counts the start if the admin starts.
   * @return Whether the admin starts (`StartAdmin()` with the setting on).
   */
  bool Boot() {
    const unsigned starts = Read();
    if (!StartAdmin(true, starts)) {
      return false;
    }
    std::array<char, kStartsTextBytesMax> text{};
    written = std::string(StartsText(StartsAfterStart(starts), text));
    return true;
  }
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_MEMORY_STARTS_FILE_HPP_
