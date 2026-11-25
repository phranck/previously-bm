/**
 * @file memory_disc_store.hpp
 * @brief A folder of CD images in memory, for the tests of the downloads and their routes.
 *
 * It starts empty, with room a test sets. A test can make the next file fail
 * to open or to be written, so the downloads' answers to a card that will not
 * write can be checked without a card.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_SOFTWARE_MEMORY_DISC_STORE_HPP_
#define PRVSLY_INTERFACE_ADMIN_SOFTWARE_MEMORY_DISC_STORE_HPP_

#include "interface/admin-software/disc_store.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace prvsly::admin {

/** @brief A disc store in memory. */
class MemoryDiscStore final : public DiscStore {
public:
  /**
   * @brief Whether a file is kept.
   * @param name Its name.
   * @return `true` where it is.
   */
  [[nodiscard]] bool Has(std::string_view name) override { return files.contains(std::string{name}); }

  /**
   * @brief The free bytes.
   * @return `room`.
   */
  [[nodiscard]] std::optional<std::uint64_t> Room() override { return room; }

  /**
   * @brief Starts a file, empty.
   * @param name Its name.
   * @return `false` where `fail_begin` is set; `true` otherwise.
   */
  [[nodiscard]] bool Begin(std::string_view name) override {
    if (fail_begin) {
      return false;
    }
    m_Open = std::string{name};
    files[m_Open] = {};
    return true;
  }

  /**
   * @brief Appends bytes to the open file.
   * @param bytes The bytes.
   * @return `false` where `fail_write` is set or nothing is open; `true` otherwise.
   */
  [[nodiscard]] bool Write(std::span<const std::uint8_t> bytes) override {
    if (fail_write || m_Open.empty()) {
      return false;
    }
    std::vector<std::uint8_t> &file = files[m_Open];
    file.insert(file.end(), bytes.begin(), bytes.end());
    return true;
  }

  /**
   * @brief Renames the open file.
   * @param written Its name.
   * @param kept The name it keeps.
   * @return `false` where no file is named @p written; `true` otherwise.
   */
  [[nodiscard]] bool Keep(std::string_view written, std::string_view kept) override {
    auto found = files.find(std::string{written});
    if (found == files.end()) {
      return false;
    }
    files[std::string{kept}] = std::move(found->second);
    files.erase(std::string{written});
    m_Open.clear();
    return true;
  }

  /**
   * @brief Deletes the open file.
   * @param written Its name.
   */
  void Drop(std::string_view written) override {
    files.erase(std::string{written});
    m_Open.clear();
  }

  /**
   * @brief Deletes the files ending in a suffix.
   * @param suffix The suffix.
   */
  void ClearEnding(std::string_view suffix) override {
    std::erase_if(files, [suffix](const auto &file) { return file.first.ends_with(suffix); });
  }

  /**
   * @brief Deletes a file.
   * @param name Its name.
   * @return `kFailed` where `fail_remove` is set; `kRemoved` where a file of that name was kept; `kAbsent` otherwise.
   */
  [[nodiscard]] DiscRemoval Remove(std::string_view name) override {
    if (fail_remove) {
      return DiscRemoval::kFailed;
    }
    return files.erase(std::string{name}) > 0 ? DiscRemoval::kRemoved : DiscRemoval::kAbsent;
  }

  /**
   * @brief The names of the files kept.
   * @return Them, in the order of their names.
   */
  [[nodiscard]] std::vector<std::string> Names() const {
    std::vector<std::string> names{};
    for (const auto &file : files) {
      names.push_back(file.first);
    }
    return names;
  }

  std::map<std::string, std::vector<std::uint8_t>, std::less<>> files{};  ///< The files, by name; none at the start.
  std::optional<std::uint64_t> room{};                                     ///< What `Room()` says; none by default, which cannot be told.
  bool fail_begin = false;                                                 ///< Whether `Begin()` fails; `false` by default.
  bool fail_write = false;                                                 ///< Whether `Write()` fails; `false` by default.
  bool fail_remove = false;                                                ///< Whether `Remove()` fails; `false` by default.

private:
  std::string m_Open{};  ///< The name of the file open; empty where none is, and at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_SOFTWARE_MEMORY_DISC_STORE_HPP_
