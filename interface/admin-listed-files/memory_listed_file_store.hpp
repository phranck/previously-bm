/**
 * @file memory_listed_file_store.hpp
 * @brief A place for the files of the list that keeps them in memory and counts what it is asked, for the tests of the routes.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_LISTED_FILES_MEMORY_LISTED_FILE_STORE_HPP_
#define PRVSLY_INTERFACE_ADMIN_LISTED_FILES_MEMORY_LISTED_FILE_STORE_HPP_

#include "core/next/next_folder.hpp"
#include "interface/admin-frame/body_leases.hpp"
#include "interface/admin-frame/body_source.hpp"
#include "interface/admin-listed-files/listed_file_store.hpp"
#include "interface/admin-listed-files/listed_files.hpp"

#include <cstddef>
#include <map>
#include <span>
#include <string>
#include <string_view>

namespace prvsly::admin {

/** @brief The files of the list in memory. */
class MemoryListedFileStore final : public ListedFileStore {
public:
  std::map<ListedFile, std::string> files;  ///< The files there are, by entry; none by default, and a file that is missing is not there.
  bool replace_fails = false;               ///< Whether `Replace()` refuses, as a card that cuts the write off; `false` by default.
  int opens = 0;                            ///< How often `Open()` was called; `0` by default.
  int replaces = 0;                         ///< How often `Replace()` was called, refused or not; `0` by default.
  std::map<ListedFile, std::string_view> paths;  ///< The card path a test gives an entry, as `kDimensionRomPath`, which `Open()` names the file by as the card's store does (`next::FileNameOf()`); none by default, and an entry without one is named by the entry's name.

  /**
   * @brief Opens a file, in a body of its own that holds a copy of its text.
   * @param file Which file.
   * @return The body, lent until its connection gives it back, if `files` has the file; `kAbsent` if not; `kBusy` if every body is lent or its buffer cannot be allocated. The name is the part of the entry's path in `paths` after its last folder, or the entry's name where `paths` has none.
   */
  ListedFileBody Open(ListedFile file) override {
    ++opens;
    const auto path = paths.find(file);
    const std::string_view name = path != paths.end() ? next::FileNameOf(path->second) : ListedFiles().at(static_cast<std::size_t>(file)).name;
    const auto found = files.find(file);
    if (found == files.end()) {
      return {.opened = {.body = nullptr, .outcome = BodyOpen::kAbsent}, .file_name = name};
    }
    Bodies::Lease *lease = m_Bodies.Take();
    if (lease == nullptr) {
      return {.opened = {.body = nullptr, .outcome = BodyOpen::kBusy}, .file_name = name};
    }
    if (!lease->Held().Assign(found->second)) {
      lease->Release();
      return {.opened = {.body = nullptr, .outcome = BodyOpen::kBusy}, .file_name = name};
    }
    return {.opened = {.body = lease, .outcome = BodyOpen::kOpened}, .file_name = name};
  }

  /**
   * @brief How many bodies are lent to answers now.
   * @return From `0` to `kBodiesPerConnection`.
   */
  [[nodiscard]] std::size_t Lent() const { return m_Bodies.LentCount(); }

  /**
   * @brief Replaces a file, as the card's rule does: whole or not at all.
   * @param file Which file.
   * @param bytes The new bytes.
   * @return `false` if `replace_fails`, and then `files` is unchanged; otherwise `true`, with the file's text set to @p bytes.
   */
  bool Replace(ListedFile file, std::span<const char> bytes) override {
    ++replaces;
    if (replace_fails) {
      return false;
    }
    files[file] = std::string(bytes.data(), bytes.size());
    return true;
  }

private:
  /// The bodies the store lends, one per connection the admin keeps.
  using Bodies = BodyLeases<HeldBytesBody, kBodiesPerConnection>;

  Bodies m_Bodies;  ///< The bodies lent to answers; none lent at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_LISTED_FILES_MEMORY_LISTED_FILE_STORE_HPP_
