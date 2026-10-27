/**
 * @file files_tree.cpp
 * @brief The folders of `GET /api/files` that are about the card: see `files_tree.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-disks/files_tree.hpp"

#include "core/memory/span_at.hpp"
#include "interface/admin-disks/card_layout.hpp"
#include "interface/admin-disks/known_systems.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::admin {

namespace {

/** @brief One application of the interface: a window the page holds, shown as a bundle. */
struct Application {
  std::string_view name{};     ///< The bundle's name, such as `Grab.app`; empty by default.
  std::string_view icon{};     ///< The picture it wears; empty by default.
  std::string_view opens{};    ///< The window it opens; empty by default.
  std::string_view label{};    ///< The catalog key of what it is called in words; empty by default.
  std::string_view version{};  ///< Its own version, which its About panel shows; empty by default.
};

/// The applications, in the order the viewer sorts them, as the Python admin's `files.APPLICATIONS` has them.
constexpr std::array<Application, 7> kApplications{{
    {.name = "Activity Monitor.app", .icon = "Monitor", .opens = "activity", .label = "app.activity-monitor", .version = "1.1.0"},
    {.name = "Config Editor.app", .icon = "defaultAppIcon", .opens = "editor", .label = "app.config-editor", .version = "1.0.2"},
    {.name = "Grab.app", .icon = "Grab", .opens = "grab", .label = "app.grab", .version = "1.0.3"},
    {.name = "Installer.app", .icon = "Installer", .opens = "installer", .label = "app.installer", .version = "1.1.2"},
    {.name = "Preferences.app", .icon = "Preferences", .opens = "preferences", .label = "app.preferences", .version = "1.0.1"},
    {.name = "Preview.app", .icon = "tiff", .opens = "preview", .label = "app.preview", .version = "1.1.0"},
    {.name = "Terminal.app", .icon = "Terminal", .opens = "terminal", .label = "app.terminal", .version = "1.0.1"},
}};

constexpr std::string_view kAppsPath = "/Apps";                  ///< Where the applications stand in the tree.
constexpr std::string_view kDisksTreePath = "/Disks";            ///< Where the disks stand.
constexpr std::string_view kBackupsTreePath = "/Disks/Backups";  ///< Where the copies stand, inside them.
constexpr std::string_view kDiscsTreePath = "/Discs";            ///< Where the discs stand.

constexpr std::string_view kFolderIcon = "folder";    ///< What a folder wears.
constexpr std::string_view kDiskIcon = "winchester";  ///< What a disk and a copy of one wear: NeXTSTEP's hard disk.
constexpr std::string_view kDiscIcon = "cdrom";       ///< What a disc wears: the compact disc NeXTSTEP 3.3 keeps in its CD file system's bundle, `/usr/filesystems/CDROM.fs`.

/** @brief A folder of the tree, as its object opens. */
struct Place {
  std::string_view name{};  ///< What it is called, which no language translates; empty by default.
  std::string_view path{};  ///< Where it stands in the tree; empty by default.
  std::string_view icon{};  ///< What it wears; empty by default.
  bool writable = true;     ///< Whether its entries may be changed; `true` by default, and for every folder here.
};

constexpr Place kApps{.name = "Apps", .path = kAppsPath, .icon = kFolderIcon, .writable = true};                         ///< The folder of the applications.
constexpr Place kDisks{.name = "Disks", .path = kDisksTreePath, .icon = kFolderIcon, .writable = true};                  ///< The folder of the disks.
constexpr Place kBackups{.name = "Backups", .path = kBackupsTreePath, .icon = kFolderIcon, .writable = true};            ///< The folder of the copies, inside it.
constexpr Place kDiscs{.name = "Discs", .path = kDiscsTreePath, .icon = kFolderIcon, .writable = true};                  ///< The folder of the discs.
constexpr Place kDocuments{.name = "Documents", .path = "/Documents", .icon = kFolderIcon, .writable = true};            ///< The folder of the documents.
constexpr Place kPictures{.name = "Pictures", .path = "/Documents/Pictures", .icon = kFolderIcon, .writable = true};     ///< The folder of the screenshots, inside it.

constexpr std::string_view kKindFolder = "folder";            ///< The kind of a folder.
constexpr std::string_view kKindApplication = "application";  ///< The kind of an application.
constexpr std::string_view kKindDisk = "disk";                ///< The kind of a disk.
constexpr std::string_view kKindBackup = "backup";            ///< The kind of a copy.
constexpr std::string_view kKindDisc = "disc";                ///< The kind of a disc.

constexpr std::string_view kKeyId = "id";              ///< What a request names an entry by.
constexpr std::string_view kKeyName = "name";          ///< What an entry is called.
constexpr std::string_view kKeyLabel = "label";        ///< What an application is called in words.
constexpr std::string_view kKeyIcon = "icon";          ///< What it wears.
constexpr std::string_view kKeyPath = "path";          ///< Where it stands in the tree.
constexpr std::string_view kKeyKind = "kind";          ///< What it is.
constexpr std::string_view kKeyOpens = "opens";        ///< The window an application opens.
constexpr std::string_view kKeyVersion = "version";    ///< An application's version.
constexpr std::string_view kKeyWritable = "writable";  ///< Whether a folder's entries may be changed.
constexpr std::string_view kKeyEntries = "entries";    ///< What a folder holds.
constexpr std::string_view kKeyBooting = "booting";    ///< Whether the machine boots a disk.
constexpr std::string_view kKeyBytes = "bytes";        ///< What an entry takes on the card.
constexpr std::string_view kKeySystem = "system";      ///< The system a copy is of, or `null`.
constexpr std::string_view kKeySlot = "slot";          ///< The drive a disc is in, or `null`.
constexpr std::string_view kKeyIso = "iso";            ///< Whether a disc says it is ISO 9660.

constexpr char kStemDot = '.';  ///< What starts the suffix a disc's shown name leaves off: `'.'`.
constexpr char kSpace = ' ';    ///< What stands between a copy's system and its number in its shown name: `' '`.

/**
 * @brief Opens a folder's object, up to its entries.
 * @param out The writer.
 * @param place The folder.
 */
void BeginFolder(json::Writer &out, const Place &place) {
  out.BeginObject();
  out.Key(kKeyName);
  out.String(place.name);
  out.Key(kKeyIcon);
  out.String(place.icon);
  out.Key(kKeyPath);
  out.String(place.path);
  out.Key(kKeyKind);
  out.String(kKindFolder);
  out.Key(kKeyWritable);
  out.Bool(place.writable);
  out.Key(kKeyEntries);
  out.BeginArray();
}

/**
 * @brief Closes a folder's object.
 * @param out The writer.
 */
void EndFolder(json::Writer &out) {
  out.EndArray();
  out.EndObject();
}

/**
 * @brief Writes a file's bytes, `0` where it cannot be read.
 * @param out The writer, after the key.
 * @param store The machine.
 * @param path The file's path.
 */
void WriteBytes(json::Writer &out, DiskStore &store, std::string_view path) {
  out.Key(kKeyBytes);
  out.Integer(static_cast<std::int64_t>(store.FileBytes(path).value_or(0)));
}

/**
 * @brief Writes the applications' folder.
 * @param out The writer.
 */
void WriteApps(json::Writer &out) {
  BeginFolder(out, kApps);
  for (const Application &application : kApplications) {
    const std::optional<TextLine> path = PathIn(kAppsPath, application.name);
    out.BeginObject();
    out.Key(kKeyName);
    out.String(application.name);
    out.Key(kKeyLabel);
    out.String(application.label);
    out.Key(kKeyIcon);
    out.String(application.icon);
    out.Key(kKeyPath);
    out.String(path ? path->View() : std::string_view{});
    out.Key(kKeyKind);
    out.String(kKindApplication);
    out.Key(kKeyOpens);
    out.String(application.opens);
    out.Key(kKeyVersion);
    out.String(application.version);
    out.EndObject();
  }
  EndFolder(out);
}

/**
 * @brief The rows of the folder of copies that are copies, newest first: by their number from the highest, then by name.
 * @param listing The folder, listed.
 * @param order Where the rows' places go.
 * @return The places, a prefix of @p order.
 */
std::span<std::size_t> NewestCopiesFirst(const next::CardFolder &listing, std::array<std::size_t, next::kFolderRows> &order) {
  const std::span<const std::string_view> names = listing.Names();
  const std::span<const bool> folders = listing.Folders();
  std::size_t count = 0;
  for (std::size_t row = 0; row < names.size(); ++row) {
    if (!At(folders, row) && At(names, row).ends_with(kDiskSuffix)) {
      At(std::span{order}, count) = row;
      ++count;
    }
  }
  const std::span<std::size_t> rows = std::span{order}.first(count);
  std::ranges::sort(rows, [names](std::size_t one, std::size_t other) {
    const std::uint64_t first = ReadCopyName(At(names, one)).number.value_or(0);
    const std::uint64_t second = ReadCopyName(At(names, other)).number.value_or(0);
    return first != second ? first > second : At(names, one) < At(names, other);
  });
  return rows;
}

/**
 * @brief Writes the folder of copies' entries.
 * @param out The writer, inside the folder's entries.
 * @param store The machine.
 * @param listing The folder of copies, listed.
 */
void WriteBackups(json::Writer &out, DiskStore &store, const next::CardFolder &listing) {
  std::array<std::size_t, next::kFolderRows> order{};
  for (const std::size_t row : NewestCopiesFirst(listing, order)) {
    const std::string_view file = At(listing.Names(), row);
    const std::optional<TextLine> card_path = PathIn(kBackupsPath, file);
    const std::optional<TextLine> tree_path = PathIn(kBackupsTreePath, file);
    if (!card_path || !tree_path) {
      continue;
    }
    const CopyName copy = ReadCopyName(file);
    TextLine shown;
    shown << (copy.system != nullptr ? copy.system->name : copy.identifier) << kSpace << copy.rest;
    out.BeginObject();
    out.Key(kKeyId);
    out.String(file);
    out.Key(kKeyName);
    out.String(shown.View());
    out.Key(kKeyIcon);
    out.String(kDiskIcon);
    out.Key(kKeyPath);
    out.String(tree_path->View());
    out.Key(kKeyKind);
    out.String(kKindBackup);
    out.Key(kKeySystem);
    if (copy.system != nullptr) {
      out.String(copy.system->identifier);
    } else {
      out.Null();
    }
    WriteBytes(out, store, card_path->View());
    out.EndObject();
  }
}

/**
 * @brief Writes the folder of disks, where there is a disk or a copy to show.
 * @param out The writer, inside the root's entries.
 * @param store The machine.
 * @param slots The drives.
 * @param listings Where the copies and the systems' folders are listed.
 */
void WriteDisks(json::Writer &out, DiskStore &store, const Slots &slots, Listings &listings) {
  next::CardFolder &listing = listings.folder;
  const std::string_view booting = BootingImage(slots);
  const bool copies = store.List(kBackupsPath, listing) && std::ranges::any_of(listing.Names(), [](std::string_view name) { return name.ends_with(kDiskSuffix); });
  bool opened = false;
  for (const KnownSystem &system : kKnownSystems) {
    const std::optional<TextLine> disk = DiskOf(store, system, listings.systems);
    const std::optional<TextLine> tree_path = PathIn(kDisksTreePath, system.identifier);
    if (!disk || !tree_path) {
      continue;
    }
    if (!opened) {
      BeginFolder(out, kDisks);
      opened = true;
    }
    out.BeginObject();
    out.Key(kKeyId);
    out.String(system.identifier);
    out.Key(kKeyName);
    out.String(system.name);
    out.Key(kKeyIcon);
    out.String(kDiskIcon);
    out.Key(kKeyPath);
    out.String(tree_path->View());
    out.Key(kKeyKind);
    out.String(kKindDisk);
    out.Key(kKeyBooting);
    out.Bool(!booting.empty() && disk->View() == booting);
    WriteBytes(out, store, disk->View());
    out.EndObject();
  }
  if (copies) {
    if (!opened) {
      BeginFolder(out, kDisks);
      opened = true;
    }
    BeginFolder(out, kBackups);
    WriteBackups(out, store, listing);
    EndFolder(out);
  }
  if (opened) {
    EndFolder(out);
  }
}

/**
 * @brief The drive a disc is in.
 * @param slots The drives.
 * @param path The disc's path.
 * @return The first drive that holds it; none if none does.
 */
std::optional<std::size_t> SlotOf(const Slots &slots, std::string_view path) {
  const auto *found = std::ranges::find_if(slots, [path](const SlotState &slot) { return slot.inserted && slot.image.View() == path; });
  return found == slots.end() ? std::nullopt : std::optional<std::size_t>(static_cast<std::size_t>(found - slots.begin()));
}

/**
 * @brief Writes the folder of discs, where there is a disc in it.
 * @param out The writer, inside the root's entries.
 * @param store The machine.
 * @param slots The drives.
 * @param listing Where the discs are listed.
 */
void WriteDiscs(json::Writer &out, DiskStore &store, const Slots &slots, next::CardFolder &listing) {
  if (!store.List(kDiscsPath, listing)) {
    return;
  }
  listing.Sort();
  bool opened = false;
  const std::span<const std::string_view> names = listing.Names();
  for (std::size_t row = 0; row < names.size(); ++row) {
    const std::string_view file = At(names, row);
    const std::optional<TextLine> card_path = PathIn(kDiscsPath, file);
    const std::optional<TextLine> tree_path = PathIn(kDiscsTreePath, file);
    if (At(listing.Folders(), row) || !IsDiscName(file) || !card_path || !tree_path) {
      continue;
    }
    if (!opened) {
      BeginFolder(out, kDiscs);
      opened = true;
    }
    out.BeginObject();
    out.Key(kKeyId);
    out.String(file);
    out.Key(kKeyName);
    out.String(file.substr(0, file.rfind(kStemDot)));
    out.Key(kKeyIcon);
    out.String(kDiscIcon);
    out.Key(kKeyPath);
    out.String(tree_path->View());
    out.Key(kKeyKind);
    out.String(kKindDisc);
    out.Key(kKeySlot);
    if (const std::optional<std::size_t> slot = SlotOf(slots, card_path->View())) {
      out.Integer(static_cast<std::int64_t>(*slot));
    } else {
      out.Null();
    }
    out.Key(kKeyIso);
    out.Bool(IsIso9660(store, card_path->View()));
    WriteBytes(out, store, card_path->View());
    out.EndObject();
  }
  if (opened) {
    EndFolder(out);
  }
}

}  // namespace

void WriteFileFolders(json::Writer &out, DiskStore &store, const Slots &slots, Listings &listings) {
  WriteApps(out);
  WriteDisks(out, store, slots, listings);
  WriteDiscs(out, store, slots, listings.folder);
  BeginFolder(out, kDocuments);
  BeginFolder(out, kPictures);
  EndFolder(out);
  EndFolder(out);
}

}  // namespace prvsly::admin
