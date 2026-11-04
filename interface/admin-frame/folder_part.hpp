/**
 * @file folder_part.hpp
 * @brief A part of the File Viewer's tree: the folders a set of routes adds to the root of `GET /api/files`.
 *
 * The tree is one object, written by `ConfigurationRoutes`
 * (`interface/admin-machine/configuration_routes.hpp`), which ends the root
 * with the Machines folder, as the Python admin's `files.tree()` does. A set
 * of routes that knows other folders of the root, such as the disks on the
 * card (`interface/admin-disks/disk_routes.hpp`), is a part of it, and writes
 * them into the root's entries before Machines.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_FOLDER_PART_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_FOLDER_PART_HPP_

#include "interface/admin-json/json_writer.hpp"

#include <cstddef>

namespace prvsly::admin {

/// The most bytes the folders of one part take in the tree as JSON: `65536`. The tree's room grows by as much for each part, and a tree that would pass its room is answered `500`.
inline constexpr std::size_t kFolderPartBytesMax = std::size_t{64} * 1024;

/** @brief Folders of the root of the File Viewer's tree. */
class FolderPart {
public:
  FolderPart() = default;
  FolderPart(const FolderPart &) = delete;
  FolderPart &operator=(const FolderPart &) = delete;
  FolderPart(FolderPart &&) = delete;
  FolderPart &operator=(FolderPart &&) = delete;
  virtual ~FolderPart() = default;

  /**
   * @brief Writes the folders, each one object, into the root's entries, which are open.
   *
   * Not `const`, because a part may list what it shows into working memory
   * of its own while it writes.
   *
   * @param entries The writer, inside the root's array of entries; it is left there.
   */
  virtual void WriteFolders(json::Writer &entries) = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_FOLDER_PART_HPP_
