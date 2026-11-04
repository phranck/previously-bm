/**
 * @file next_browser.hpp
 * @brief The state of Insert Disk...'s browser: the columns of the path
 *        shown, what is chosen in each, and how the keys and clicks move
 *        through the card's folders as NeXTSTEP 3.3's Open panel does.
 *
 * The first column is the card's root. Choosing a folder opens a column
 * beside it holding what the folder holds, choosing a disk image opens none.
 * The column the keyboard is at is the active one; the browser shows two
 * columns at once, the last two of the path unless the strip along its foot
 * moved the view. It knows nothing of pixels: a column scrolls by rows, and
 * how many rows its list shows is told to it.
 *
 * Pure, so `next_browser_test.cpp` tests it on the host. It holds up to
 * `kBrowserDepth` folders of up to `kFolderRows` rows each in its own
 * buffers, a few tens of kilobytes, so it is built once and kept.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NEXT_NEXT_BROWSER_HPP_
#define PRVSLY_CORE_NEXT_NEXT_BROWSER_HPP_

#include "core/next/next_folder.hpp"
#include "core/next/next_rows.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::next {

/**
 * @brief Reads a folder of the card.
 * @param folder The folder from the card's root, its names separated by `/`:
 *        `""` for the root.
 * @param out Where its folders and disk images go, emptied first; left empty
 *        where the folder can't be read.
 * @return `true` once it is read; `false` where it can't be.
 */
using ReadFolder = bool (*)(std::string_view folder, CardFolder &out);

/// The most columns a path has: `8`, the root and seven folders below it. A
/// folder chosen in the last column opens no more.
inline constexpr std::size_t kBrowserDepth = 8;

/** @brief The browser's state. */
class CardBrowser {
public:
  /**
   * @brief A browser that reads the card with a function.
   * @param read How a folder is read; null, the default, reads nothing, so
   *        every folder is empty.
   */
  explicit CardBrowser(ReadFolder read = nullptr) noexcept : m_Read(read) {}

  CardBrowser(const CardBrowser &) = delete;
  CardBrowser &operator=(const CardBrowser &) = delete;
  CardBrowser(CardBrowser &&) = delete;
  CardBrowser &operator=(CardBrowser &&) = delete;
  ~CardBrowser() = default;

  /**
   * @brief Tells it how many rows a column's list shows at once.
   * @param rows The rows, from `1`; `0` counts as `1`. `1` until set.
   */
  void SetRowsInView(std::size_t rows);

  /**
   * @brief Opens on the folder last remembered, `kDisksFolder` at first.
   *
   * @see Open(std::string_view)
   */
  void Open();

  /**
   * @brief Opens on a folder: the root and each folder of the path read, each
   *        one chosen in its column, and the folder itself the last column
   *        with nothing chosen and the keyboard at it.
   * @param folder The folder from the card's root, its names separated by
   *        `/`; `""` for the root. A name that is no folder in its column, or
   *        a path deeper than `kBrowserDepth` columns, ends the path there.
   */
  void Open(std::string_view folder);

  /** @brief Remembers the folder the active column is of, which `Open()` opens on next. */
  void Remember();

  /**
   * @brief Moves the choice for a key.
   * @param move Which way.
   * @return `true` where the browser changed; `false` where the key did
   *         nothing, such as Left in the first column, Right with no folder
   *         chosen, or Down at the last row.
   */
  bool Go(Move move);

  /**
   * @brief Chooses a row, as a click on it does: its column becomes the
   *        active one, the columns after it close, and a folder opens its own.
   * @param column The column, from `0`.
   * @param row The row in it, from `0`.
   * @return `true` once it is chosen; `false` for a column or a row that is
   *         not there.
   */
  bool Choose(std::size_t column, std::size_t row);

  /**
   * @brief Scrolls a column's rows by one, as its scroller's arrows do.
   * @param column The column, from `0`.
   * @param move `Move::Up` or `Move::Down`; any other does nothing.
   * @return `true` where the column moved; `false` at its end, for another
   *         move, and for a column that is not there.
   */
  bool ScrollRows(std::size_t column, Move move);

  /**
   * @brief Moves the view along the path by one column, as the strip along
   *        the foot does.
   * @param move `Move::Left` or `Move::Right`; any other does nothing.
   * @return `true` where the view moved; `false` at the path's end and for
   *         another move.
   */
  bool ScrollView(Move move);

  /**
   * @brief How many columns the path has.
   * @return From `1`; the root is always one.
   */
  [[nodiscard]] std::size_t Columns() const { return m_nColumns; }

  /**
   * @brief The column the keyboard is at.
   * @return Its index, from `0`.
   */
  [[nodiscard]] std::size_t Active() const { return m_nActive; }

  /**
   * @brief The first of the two columns in view.
   * @return Its index, from `0`; the second is the one after it.
   */
  [[nodiscard]] std::size_t First() const { return m_nFirst; }

  /**
   * @brief A column's rows.
   * @param column The column; one that is not there gives an empty folder.
   * @return The folder, valid until the browser opens a folder or chooses.
   */
  [[nodiscard]] const CardFolder &Folder(std::size_t column) const;

  /**
   * @brief The row chosen in a column.
   * @param column The column.
   * @return Its index; none for nothing chosen and for a column that is not there.
   */
  [[nodiscard]] std::optional<std::size_t> Chosen(std::size_t column) const;

  /**
   * @brief The first row a column shows.
   * @param column The column.
   * @return Its index, from `0`; `0` for a column that is not there.
   */
  [[nodiscard]] std::size_t Top(std::size_t column) const;

  /**
   * @brief A column's title.
   * @param column The column.
   * @return `"/"` for the first, the card's root; the folder's name for the
   *         others; empty for a column that is not there. Valid until the
   *         browser opens a folder or chooses.
   */
  [[nodiscard]] std::string_view Title(std::size_t column) const;

  /**
   * @brief Whether a disk image is chosen, which Insert needs.
   * @return `true` if the active column has a disk image chosen; `false` for
   *         a folder chosen and for nothing.
   */
  [[nodiscard]] bool ImageChosen() const;

  /**
   * @brief The path of the disk image chosen.
   * @param out Where it goes with its NUL: the folder and the name, from the
   *        card's root, separated by `/`.
   * @return `true` once it is written; `false` with no image chosen or a
   *         path that doesn't fit, and then @p out is left as it was.
   */
  [[nodiscard]] bool ImagePath(std::span<char> out) const;

private:
  /**
   * @brief The path of the folder a column holds.
   * @param column The column.
   * @param out Where it goes with its NUL.
   * @return Its length; none where it doesn't fit.
   */
  [[nodiscard]] std::optional<std::size_t> FolderPath(std::size_t column, std::span<char> out) const;

  /**
   * @brief Reads a folder with the function it was given.
   * @param folder The folder from the card's root.
   * @param out Where its rows go.
   */
  void Read(std::string_view folder, CardFolder &out) const;

  /**
   * @brief Reads the folder chosen in a column into the column after it, which
   *        then stands with nothing chosen at its top.
   * @param column The column the folder is chosen in.
   */
  void OpenBeside(std::size_t column);

  /** @brief Puts the view on the last two columns and a column's rows so its choice shows. */
  void Follow();

  /**
   * @brief A column's rows and how many it shows, for its `RowChoice`.
   * @param column The column.
   * @return The list.
   */
  [[nodiscard]] RowList ListOf(std::size_t column) const;

  ReadFolder m_Read;                                           ///< How a folder is read; null reads nothing.
  std::array<CardFolder, kBrowserDepth> m_Folders{};           ///< Each column's rows; empty at the start.
  std::array<RowChoice, kBrowserDepth> m_Rows{};               ///< Each column's chosen row and first row shown; nothing chosen at the top at the start.
  std::size_t m_nColumns = 1;                                  ///< The columns of the path, from `1`; the root alone at the start.
  std::size_t m_nActive = 0;                                   ///< The column the keyboard is at; the root at the start.
  std::size_t m_nFirst = 0;                                    ///< The first column in view; `0` at the start.
  std::size_t m_nRowsInView = 1;                               ///< The rows a list shows, from `1`; `1` until set.
  std::array<char, kCardPathBytes> m_Last{};                   ///< The folder remembered, with its NUL; empty until `Remember()`.
  bool m_bRemembered = false;                                  ///< Whether `m_Last` holds a folder, the root's empty path included; `false` at the start, when `kDisksFolder` stands for it.
};

}  // namespace prvsly::next

#endif  // PRVSLY_CORE_NEXT_NEXT_BROWSER_HPP_
