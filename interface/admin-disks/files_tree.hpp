/**
 * @file files_tree.hpp
 * @brief The folders of `GET /api/files` that are about the card: the applications, the disks, the discs and the documents, as the File Viewer shows them.
 *
 * They are the Python admin's (`files.tree` in phranck/previously's
 * `admin/previously/files.py`), in its order: the applications under
 * `/Apps`, the disks on the card under `/Disks` with their copies under
 * `/Disks/Backups`, the discs under `/Discs`, and `/Documents/Pictures`. The
 * kernel keeps no pictures yet, so that folder is empty. A folder of the
 * card lists at most `next::kFolderRows` files. The root and its Machines
 * folder are written by `ConfigurationRoutes`, which asks `DiskRoutes` for
 * these folders as a `FolderPart`. Pure but for the store it is given, so
 * `disk_routes_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_DISKS_FILES_TREE_HPP_
#define PRVSLY_INTERFACE_ADMIN_DISKS_FILES_TREE_HPP_

#include "interface/admin-disks/card_layout.hpp"
#include "interface/admin-disks/disk_store.hpp"
#include "interface/admin-json/json_writer.hpp"

namespace prvsly::admin {

/**
 * @brief Writes the folders, each one object: Apps, Disks where there is a disk or a copy, Discs where there is a disc, and Documents.
 * @param out The writer, inside the root's entries; it is left there.
 * @param store The machine.
 * @param slots The NeXT's drives, which say the disk it boots and where each disc is.
 * @param listings Where the copies, the discs and the systems' folders are listed; their rows are lost.
 */
void WriteFileFolders(json::Writer &out, DiskStore &store, const Slots &slots, Listings &listings);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_DISKS_FILES_TREE_HPP_
