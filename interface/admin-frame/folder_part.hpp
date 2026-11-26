/**
 * @file folder_part.hpp
 * @brief A part of the File Viewer's tree: the folders a set of routes adds to the root of `GET /api/files`.
 *
 * The tree is one object, written by `ConfigurationRoutes`
 * (`interface/admin-machine/configuration_routes.hpp`), which orders the
 * root's folders as the Python admin's `files.tree()` does. A set of routes
 * that knows other folders of the root is a part of it, and writes them into
 * the root's entries: the disks on the card
 * (`interface/admin-disks/disk_routes.hpp`) before Machines, the software
 * catalog (`interface/admin-software/software_routes.hpp`) after it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_FOLDER_PART_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_FOLDER_PART_HPP_

#include "interface/admin-json/json_writer.hpp"

#include <cstddef>
#include <string>
#include <string_view>

namespace prvsly::admin {

/// The room the folders of one part start with in the tree as JSON: `65536`. The tree's room starts at as much more for each part and doubles while the tree does not fit, up to `kTreeRoomMax` in `configuration_routes.hpp`.
inline constexpr std::size_t kFolderPartBytesMax = std::size_t{64} * 1024;

inline constexpr std::string_view kTreeKeyId = "id";              ///< What a request names an entry of the tree by.
inline constexpr std::string_view kTreeKeyName = "name";          ///< What an entry of the tree is called.
inline constexpr std::string_view kTreeKeyIcon = "icon";          ///< What it wears.
inline constexpr std::string_view kTreeKeyPath = "path";          ///< Where it stands in the tree.
inline constexpr std::string_view kTreeKeyKind = "kind";          ///< What it is.
inline constexpr std::string_view kTreeKeyWritable = "writable";  ///< Whether a folder's entries may be changed.
inline constexpr std::string_view kTreeKeyEntries = "entries";    ///< What a folder holds.
inline constexpr std::string_view kTreeKindFolder = "folder";     ///< The `kind` of a folder.

inline constexpr std::string_view kTreeFolderIcon = "folder";  ///< What every folder but the root wears, the Python admin's `FOLDER_ICON`.
/// What a disc wears, the Python admin's `DISC_ICON`: the compact disc NeXTSTEP 3.3 keeps in its CD file system's bundle, `/usr/filesystems/CDROM.fs`.
inline constexpr std::string_view kTreeDiscIcon = "cdrom";
inline constexpr char kTreePathStep = '/';  ///< What stands between the steps of a path in the tree: `'/'`.
/// Where the discs stand in the tree, `"/Discs"`: the files tree (`interface/admin-disks/files_tree.cpp`) writes the folder, and a downloaded software entry names its image there.
inline constexpr std::string_view kTreeDiscsPath = "/Discs";

/** @brief Where an entry of the tree stands: its folder and its own step, named, so the two cannot change places. */
struct TreePlace {
  std::string_view folder{};  ///< The folder's path, such as `/Machines/User`; empty, the root, by default.
  std::string_view step{};    ///< The entry's own step, such as its identifier; empty by default.
};

/**
 * @brief The path of an entry of the tree: its folder's path, `kTreePathStep` and its own step.
 * @param place The folder and the step, such as `/Machines/User` and `Cube`.
 * @return The path, such as `/Machines/User/Cube`.
 */
[[nodiscard]] inline std::string TreePathIn(const TreePlace &place) {
  std::string path{place.folder};
  path += kTreePathStep;
  path += place.step;
  return path;
}

/** @brief A folder of the tree, as its object opens. */
struct TreeFolder {
  std::string_view name{};  ///< What it is called, which no language translates; empty by default.
  std::string_view path{};  ///< Where it stands in the tree; empty by default.
  std::string_view icon{};  ///< What it wears; empty by default.
  bool writable = true;     ///< Whether its entries may be changed; `true` by default, as the Python admin's `files._folder()` has it.
};

/**
 * @brief Opens a folder's object, up to its entries, as the Python admin's `files._folder()` writes one.
 * @param out A writer at a value's place; it is left inside the folder's entries.
 * @param folder The folder.
 */
inline void OpenTreeFolder(json::Writer &out, const TreeFolder &folder) {
  out.BeginObject();
  out.Key(kTreeKeyName);
  out.String(folder.name);
  out.Key(kTreeKeyIcon);
  out.String(folder.icon);
  out.Key(kTreeKeyPath);
  out.String(folder.path);
  out.Key(kTreeKeyKind);
  out.String(kTreeKindFolder);
  out.Key(kTreeKeyWritable);
  out.Bool(folder.writable);
  out.Key(kTreeKeyEntries);
  out.BeginArray();
}

/**
 * @brief Closes a folder `OpenTreeFolder()` opened.
 * @param out The writer, inside the folder's entries.
 */
inline void CloseTreeFolder(json::Writer &out) {
  out.EndArray();
  out.EndObject();
}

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
