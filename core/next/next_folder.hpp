/**
 * @file next_folder.hpp
 * @brief A folder on the card as Insert Disk... lists it: the folders and
 *        disk images it holds, folders first, each group in the alphabet's
 *        order in any case; or as Choose ROM... lists the ROMs.
 *
 * The card's reader fills one (`emulator/previous/machine/card_folders.hpp`)
 * and the Cockpit's chooser shows it as a column of its browser
 * (`core/next/next_browser.hpp`). It holds its names in a buffer of its
 * own, of a fixed size, as the Pi's heap gives null rather than throwing
 * when it runs out (`core/memory/heap_array.hpp`). Pure, so
 * `next_folder_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NEXT_NEXT_FOLDER_HPP_
#define PRVSLY_CORE_NEXT_NEXT_FOLDER_HPP_

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::next {

/// The folder on the card that holds the disk images: `"disks"`, which
/// Insert Disk... opens on at first.
inline constexpr std::string_view kDisksFolder = "disks";
/// The folder on the card that holds the NeXT's ROMs: `"roms"`, which the
/// emulator searches first and Choose ROM... lists (`card/roms.txt`).
inline constexpr std::string_view kRomsFolder = "roms";
/// What separates the names of a path on the card: `'/'`.
inline constexpr char kPathSeparator = '/';
/// The most bytes of a path from the card's root, its NUL included: `640`.
/// A longer one is neither opened nor remembered nor inserted.
inline constexpr std::size_t kCardPathBytes = 640;
/// The most rows a folder lists: `128`. A folder holding more lists the
/// first the card gives.
inline constexpr std::size_t kFolderRows = 128;
/// The most bytes its names take together: `4096`, room for `128` names of
/// `32` bytes. A name past them is left out.
inline constexpr std::size_t kFolderNameBytes = 4096;

/**
 * @brief A path's file name, without the folders before it.
 * @param path The path, any.
 * @return What follows its last `kPathSeparator`; the whole path without
 *         one, and nothing for a path that ends in one.
 */
[[nodiscard]] constexpr std::string_view FileNameOf(std::string_view path) {
  const std::size_t separator = path.rfind(kPathSeparator);
  return separator == std::string_view::npos ? path : path.substr(separator + 1);
}

/**
 * @brief Whether a file's name is a ROM's: `.bin` or `.rom`, in any case.
 *        The emulator's ROM search looks at no other file, and the fetch of
 *        a system copies ROMs only into a `kRomsFolder` without one that
 *        starts a NeXT (`IsDimensionRomName()`).
 * @param name The name.
 * @return `true` if it is, `false` if not.
 */
[[nodiscard]] bool IsRomName(std::string_view name);

/**
 * @brief Whether a ROM's name is a NeXTdimension board's: it starts `ND_` in
 *        any case, as Previous's `ND_step1_v43.BIN`, which every card ships
 *        in `kRomsFolder`. Such a ROM starts no NeXT, so the fetch of a
 *        system copies the archive's ROMs beside it, and the emulator files it
 *        under the board (`KindOfRom()` in
 *        `emulator/previous/machine/machine_rules.hpp`).
 * @param name The name, any.
 * @return `true` if it starts so, `false` if not.
 */
[[nodiscard]] bool IsDimensionRomName(std::string_view name);

/**
 * @brief A folder's rows: the folders and disk images it holds, or the ROMs,
 *        each with what stands beside it in a list.
 *
 * Its names point into its own buffer, so it is neither copied nor moved.
 */
class CardFolder {
public:
  CardFolder() = default;
  CardFolder(const CardFolder &) = delete;
  CardFolder &operator=(const CardFolder &) = delete;
  CardFolder(CardFolder &&) = delete;
  CardFolder &operator=(CardFolder &&) = delete;
  ~CardFolder() = default;

  /** @brief Empties it, as a folder holding nothing. */
  void Clear();

  /**
   * @brief Adds a row at the end.
   * @param name The folder's or the image's name, UTF-8, without its folder;
   *        an empty one is left out.
   * @param folder `true` for a folder, which the browser marks with its
   *        arrow; `false` for a disk image or a ROM.
   * @param note What a list shows beside the row, smaller and gray, as the
   *        machines a ROM starts (`RomMachines()` in
   *        `emulator/previous/machine/machine_rules.hpp`); it outlives the
   *        folder, a string literal. Empty, the default, for nothing.
   * @return `true` once it is a row; `false` with `kFolderRows` rows already,
   *         or without room for its name, and then it is left out.
   */
  bool Add(std::string_view name, bool folder, std::string_view note = {});

  /** @brief Orders the rows: the folders first, then the images, each group
   *         in the alphabet's order in any case (`BeforeAnyCase()`). */
  void Sort();

  /**
   * @brief The rows' names, in order.
   * @return Them, valid while it is neither changed nor gone.
   */
  [[nodiscard]] std::span<const std::string_view> Names() const { return std::span{m_Names}.first(m_nRows); }

  /**
   * @brief Which rows are folders, by row.
   * @return `true` for a folder, as many as `Names()`.
   */
  [[nodiscard]] std::span<const bool> Folders() const { return std::span{m_Folders}.first(m_nRows); }

  /**
   * @brief What stands beside each row, by row.
   * @return Each row's note as `Add()` was given it, empty for none, as many
   *         as `Names()`.
   */
  [[nodiscard]] std::span<const std::string_view> Notes() const { return std::span{m_Notes}.first(m_nRows); }

  /**
   * @brief The row of a name.
   * @param name The name, as the card writes it.
   * @return Its row, from `0`, the first of two the same; none where no row
   *         has it.
   */
  [[nodiscard]] std::optional<std::size_t> Find(std::string_view name) const;

  /**
   * @brief Whether it holds every row it was given since it was last emptied.
   * @return `true` for a new folder and after `Clear()`; `false` once `Add()`
   *         left a row out because `kFolderRows` rows were there or its name
   *         did not fit. An empty name, which is left out too, does not count.
   */
  [[nodiscard]] bool Complete() const { return m_bComplete; }

private:
  std::array<char, kFolderNameBytes> m_Text{};        ///< The names, one after another; all `0` at the start.
  std::size_t m_nTextUsed = 0;                        ///< The bytes of `m_Text` taken, from the start; none at the start.
  std::array<std::string_view, kFolderRows> m_Names{};  ///< Each row's name, in `m_Text`; the first `m_nRows` count, none at the start.
  std::array<bool, kFolderRows> m_Folders{};          ///< Whether each row is a folder; all `false` at the start.
  std::array<std::string_view, kFolderRows> m_Notes{};  ///< What stands beside each row; the first `m_nRows` count, none at the start.
  std::size_t m_nRows = 0;                            ///< The rows, from `0` to `kFolderRows`; none at the start.
  bool m_bComplete = true;                            ///< Whether no row was left out for want of room since `Clear()`, as `Complete()` says; `true` at the start.
};

}  // namespace prvsly::next

#endif  // PRVSLY_CORE_NEXT_NEXT_FOLDER_HPP_
