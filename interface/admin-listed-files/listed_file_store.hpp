/**
 * @file listed_file_store.hpp
 * @brief Where the files of the list are kept: each one read as the body of an answer, and replaced whole.
 *
 * The routes know nothing of the card. A board hands them a store: the Pi
 * keeps the files on the card (`CardListedFileStore`), the tests keep them in
 * memory (`MemoryListedFileStore`). Only the entries of `ListedFile` exist for
 * a store, so no path reaches it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_LISTED_FILES_LISTED_FILE_STORE_HPP_
#define PRVSLY_INTERFACE_ADMIN_LISTED_FILES_LISTED_FILE_STORE_HPP_

#include "interface/admin-frame/body_leases.hpp"
#include "interface/admin-listed-files/listed_files.hpp"

#include <span>
#include <string_view>

namespace prvsly::admin {

/** @brief A file of the list, opened to be sent. */
struct ListedFileBody {
  OpenedBody opened{};         ///< The file's bytes, lent to the answer until its connection gives them back (`BodyLeases`), and what came of the opening; nothing, `kAbsent`, by default.
  std::string_view file_name;  ///< The file's own name, without a folder, which the download names it by; it lives as long as the store. Empty by default.
};

/** @brief The place the files of the list are kept. */
class ListedFileStore {
public:
  ListedFileStore() = default;
  ListedFileStore(const ListedFileStore &) = delete;
  ListedFileStore &operator=(const ListedFileStore &) = delete;
  ListedFileStore(ListedFileStore &&) = delete;
  ListedFileStore &operator=(ListedFileStore &&) = delete;
  virtual ~ListedFileStore() = default;

  /**
   * @brief Opens a file to be sent, in a body of its own that no other answer is given while its connection reads it.
   * @param file Which file.
   * @return Its bytes and its name: `kOpened` with the body; `kAbsent` if the file is not there or cannot be opened; `kBusy` if every body the store lends is still being sent. `file_name` is set either way.
   */
  [[nodiscard]] virtual ListedFileBody Open(ListedFile file) = 0;

  /**
   * @brief Replaces a file with new bytes, so a failure at any step leaves the old file in place.
   * @param file Which file; never `kLog` or `kOlderLog`, which take no upload.
   * @param bytes The new bytes, at most the entry's `upload_bytes_max`.
   * @return `true` once the new bytes are the file; `false` if the store could not write them, and then the old file is unchanged.
   */
  [[nodiscard]] virtual bool Replace(ListedFile file, std::span<const char> bytes) = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_LISTED_FILES_LISTED_FILE_STORE_HPP_
