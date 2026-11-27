/**
 * @file memory_software_store.hpp
 * @brief A place for the software catalog's file of changes and covers that keeps them in memory: the desktop's, and the tests'.
 *
 * The file starts absent and no cover is kept. A test can make the file
 * unreadable and make the next replacement fail, so the routes' answers to a
 * card that will not read or write can be checked without a card.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_SOFTWARE_MEMORY_SOFTWARE_STORE_HPP_
#define PRVSLY_INTERFACE_ADMIN_SOFTWARE_MEMORY_SOFTWARE_STORE_HPP_

#include "interface/admin-software/software_catalog.hpp"
#include "interface/admin-software/software_covers.hpp"
#include "interface/admin-software/software_store.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace prvsly::admin {

/** @brief A software store in memory. */
class MemorySoftwareStore final : public SoftwareStore {
public:
  /**
   * @brief Reads the file of changes whole.
   * @param text Where its text goes; replaced only when the outcome is `kFound`.
   * @return `kFailed` after `MakeUnreadable()` or for a text longer than `kSoftwareFileBytesMax`; `kAbsent` for a file never written; `kFound` otherwise.
   */
  [[nodiscard]] ReadOutcome ReadCatalog(std::string &text) override {
    if (m_bUnreadable || (m_Text && m_Text->size() > kSoftwareFileBytesMax)) {
      return ReadOutcome::kFailed;
    }
    if (!m_Text) {
      return ReadOutcome::kAbsent;
    }
    text = *m_Text;
    return ReadOutcome::kFound;
  }

  /**
   * @brief Replaces the file of changes with new text.
   * @param text The new text.
   * @return `false`, and the old text left as it was, after `FailNextReplace()` or for a text longer than `kSoftwareFileBytesMax`; `true` otherwise, and the file reads again.
   */
  [[nodiscard]] bool ReplaceCatalog(std::string_view text) override {
    ++m_nReplaces;
    if (m_bFailNextReplace || text.size() > kSoftwareFileBytesMax) {
      m_bFailNextReplace = false;
      return false;
    }
    Put(text);
    return true;
  }

  /**
   * @brief Reads a kept cover.
   * @param name What it is kept as.
   * @param bytes Where its bytes go.
   * @return How many of its bytes went into @p bytes; none where nothing is kept under @p name.
   */
  [[nodiscard]] std::optional<std::size_t> ReadCover(std::string_view name, std::span<std::uint8_t> bytes) override {
    const auto found = m_Covers.find(std::string{name});
    if (found == m_Covers.end()) {
      return std::nullopt;
    }
    const std::size_t count = std::min(bytes.size(), found->second.size());
    std::ranges::copy(std::span<const std::uint8_t>{found->second}.first(count), bytes.begin());
    return count;
  }

  /**
   * @brief Deletes every cover kept for an entry.
   * @param identifier The entry's identifier.
   */
  void ForgetCovers(std::string_view identifier) override {
    std::erase_if(m_Covers, [identifier](const auto &kept) { return IsKeptCoverOf(identifier, kept.first); });
  }

  /**
   * @brief Puts a text in the file without counting it as a replacement, as a file a card already holds.
   * @param text Its text.
   */
  void Put(std::string_view text) {
    m_Text = std::string(text);
    m_bUnreadable = false;
  }

  /** @brief Makes the file read as there and unreadable, until it is replaced or put. */
  void MakeUnreadable() { m_bUnreadable = true; }

  /** @brief Makes the next `ReplaceCatalog()` fail. */
  void FailNextReplace() { m_bFailNextReplace = true; }

  /**
   * @brief The file's text as the store holds it.
   * @return The text; none for a file never written.
   */
  [[nodiscard]] const std::optional<std::string> &Text() const { return m_Text; }

  /**
   * @brief How often `ReplaceCatalog()` was called, failed or not.
   * @return The count; `0` at the start.
   */
  [[nodiscard]] unsigned Replaces() const { return m_nReplaces; }

  /**
   * @brief Keeps a cover, as #603's fetch would.
   * @param name What it is kept as.
   * @param bytes Its bytes.
   */
  void PutCover(std::string_view name, std::span<const std::uint8_t> bytes) { m_Covers[std::string{name}] = std::vector<std::uint8_t>(bytes.begin(), bytes.end()); }

  /**
   * @brief The names of the covers kept.
   * @return Them, in the order of their names.
   */
  [[nodiscard]] std::vector<std::string> Covers() const {
    std::vector<std::string> names;
    for (const auto &kept : m_Covers) {
      names.push_back(kept.first);
    }
    return names;
  }

private:
  std::optional<std::string> m_Text{};                           ///< The file's text; none, an absent file, at the start.
  bool m_bUnreadable = false;                                    ///< Whether the file reads as there and unreadable; `false` at the start.
  bool m_bFailNextReplace = false;                               ///< Whether the next `ReplaceCatalog()` fails; `false` at the start.
  unsigned m_nReplaces = 0;                                      ///< The calls of `ReplaceCatalog()`; `0` at the start.
  std::map<std::string, std::vector<std::uint8_t>, std::less<>> m_Covers{};  ///< The covers kept, by the name they are kept as; none at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_SOFTWARE_MEMORY_SOFTWARE_STORE_HPP_
