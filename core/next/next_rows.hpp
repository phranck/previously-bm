/**
 * @file next_rows.hpp
 * @brief The chosen row of a list of rows and how far the list is scrolled:
 *        what Insert Disk...'s browser keeps for each of its columns and New
 *        Blank Disk...'s list keeps for its sizes.
 *
 * It knows nothing of pixels: the list scrolls by rows, and how many rows it
 * shows is told to it with each call. Pure, so `next_rows_test.cpp` tests it
 * on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NEXT_NEXT_ROWS_HPP_
#define PRVSLY_CORE_NEXT_NEXT_ROWS_HPP_

#include <cstddef>
#include <cstdint>
#include <optional>

namespace prvsly::next {

/** @brief Where a key moves the choice. */
enum class Move : std::uint8_t {
  Up,     ///< One row up in the list or the active column; from nothing chosen, to its last row. The default.
  Down,   ///< One row down; from nothing chosen, to its first row.
  Right,  ///< Into the folder chosen, choosing the first row of what it holds: a browser's.
  Left,   ///< Back to the folder the active column is of, which stays chosen: a browser's.
};

/** @brief How many rows a list has and how many of them it shows at once. */
struct RowList {
  std::size_t rows = 0;     ///< The rows the list has, from `0`, the default.
  std::size_t in_view = 1;  ///< The rows it shows at once, from `1`, the default; `0` counts as `1`.
};

/** @brief A list's chosen row and the first row it shows. */
class RowChoice {
public:
  /** @brief Chooses nothing and scrolls to the top, as a list just opened stands. */
  void Clear() {
    m_Chosen.reset();
    m_nTop = 0;
  }

  /**
   * @brief The row chosen.
   * @return Its index, from `0`; none at the start and after `Clear()`.
   */
  [[nodiscard]] std::optional<std::size_t> Chosen() const { return m_Chosen; }

  /**
   * @brief The first row shown.
   * @return Its index, from `0`; `0` at the start.
   */
  [[nodiscard]] std::size_t Top() const { return m_nTop; }

  /**
   * @brief The row an up or down key moves the choice to.
   * @param move `Move::Up` or `Move::Down`; any other gives none.
   * @param rows The rows the list has.
   * @return Up from nothing chosen gives the last row, down the first; up from
   *         the first row stays on it, down from the last stays on it. None
   *         for a list without rows, for another move, and where the choice
   *         stays.
   */
  [[nodiscard]] std::optional<std::size_t> Toward(Move move, std::size_t rows) const;

  /**
   * @brief Chooses a row and scrolls just far enough for it to show.
   * @param row The row, from `0`.
   * @param list The list.
   * @return `true` once it is chosen; `false` for a row the list doesn't have,
   *         and then nothing changed.
   */
  bool Pick(std::size_t row, const RowList &list);

  /**
   * @brief Moves the choice for an up or down key, as `Toward()` says.
   * @param move Which way.
   * @param list The list.
   * @return `true` where the choice moved; `false` where the key did nothing.
   */
  bool Step(Move move, const RowList &list);

  /**
   * @brief Scrolls by one row, as the list's scroller arrows do.
   * @param move `Move::Up` or `Move::Down`; any other does nothing.
   * @param list The list.
   * @return `true` where the list moved; `false` at its end and for another
   *         move.
   */
  bool Scroll(Move move, const RowList &list);

  /**
   * @brief Scrolls just far enough for the chosen row to show, and no further
   *        than the list can be scrolled.
   * @param list The list.
   */
  void Reveal(const RowList &list);

private:
  /**
   * @brief The most the list can be scrolled.
   * @param list The list.
   * @return Its rows less those in view, from `0`.
   */
  [[nodiscard]] static std::size_t MostTop(const RowList &list);

  std::optional<std::size_t> m_Chosen;  ///< The row chosen; none at the start.
  std::size_t m_nTop = 0;               ///< The first row shown; `0` at the start.
};

}  // namespace prvsly::next

#endif  // PRVSLY_CORE_NEXT_NEXT_ROWS_HPP_
