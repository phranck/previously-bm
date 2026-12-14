/**
 * @file menu.hpp
 * @brief A menu of the kit: its title bar and its entries, each plain, lit
 *        or disabled.
 *
 * As the admin draws `nx-menu` (`design/kit/menu.css` and
 * `design/kit/base.css`), every measure out of the kit's tokens
 * (`prvsly_kit_tokens.hpp`), and as NeXTSTEP 3.3 draws its Workspace menu.
 * The menu is a column of raised cells standing edge to edge, with no frame
 * of its own: the title bar `kit::kMenuTitle` rows tall, its title in bold
 * white on black and cut with an ellipsis where it runs long, and each entry
 * `kit::kRow` rows tall, the last one too. Each entry has its words at the
 * left and its shortcut at the right, both at the words' size, their
 * capitals in the middle of the entry's face as NeXTSTEP's are. A shortcut
 * stands centered in a column `kit::kShortcutColumn` wide, which ends where
 * the entry's end inset begins, so the shortcuts of a menu stand on one axis
 * whatever their letters are, and an entry with a shortcut keeps
 * `kit::kShortcutGap` between its words and that column. The menu is as wide
 * as its widest entry, and never narrower than `kit::kMenuWidthMin`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_NEXTSTEP_MENU_HPP_
#define PRVSLY_INTERFACE_NEXTSTEP_MENU_HPP_

#include "interface/nextstep/canvas.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::nextstep {

/** @brief How an entry is drawn. */
enum class EntryState {
  Plain,     ///< Black words on the menu's gray; the default.
  Lit,       ///< The entry about to be chosen: a white face, black words.
  Disabled,  ///< One that would do nothing now: dark gray words, in place.
};

/** @brief One entry of a menu. */
struct MenuEntry {
  /// Its words, UTF-8; empty by default.
  std::string_view text{};
  /// Its shortcut, UTF-8, at the words' size, centered in the shortcuts'
  /// column at the entry's right; empty, the default, for none, which
  /// leaves the entry without that column and the gap before it.
  std::string_view key{};
  /// How it is drawn; `EntryState::Plain` by default.
  EntryState state = EntryState::Plain;
  /// Start a group after a kit separator, ignored on the first visible entry.
  /// A gap has no entry of its own, so it has no shortcut or selection index.
  bool starts_group = false;
};

/**
 * @brief How wide one entry is laid out, before its cell is put on pixels.
 * @param entry The entry; its words and whether it has a shortcut decide the
 *        width, the shortcut's letter doesn't.
 * @return Its width to a fraction, as the kit's box model adds it up: the
 *         cell's edge, `kit::kEntryInsetStart`, the words, for an entry with
 *         a shortcut `kit::kShortcutGap` and `kit::kShortcutColumn`,
 *         `kit::kEntryInsetEnd` and the cell's edge. A menu is as wide as its
 *         widest entry and a pop-up list's as its widest row (`popup.hpp`).
 */
[[nodiscard]] float EntryWidth(const MenuEntry &entry);

/**
 * @brief Draws one entry: its cell, white where it is lit, its words at the
 *        left and its shortcut centered in the shortcuts' column at the
 *        right.
 * @param canvas Where; what falls outside it is left out.
 * @param cell The cell, `kit::kRow` tall, its raised edge on its outermost
 *        pixels.
 * @param right The inner right edge of the column of cells, to a fraction.
 *        The shortcuts' column, `kit::kShortcutColumn` wide, ends
 *        `kit::kEntryInsetEnd` before it, and a shortcut wider than the
 *        column runs over both its sides alike.
 * @param entry The entry.
 */
void DrawMenuEntry(Canvas &canvas, const Rect &cell, float right, const MenuEntry &entry);

/**
 * @brief How wide a menu is drawn.
 * @param entries Its entries; their words and which of them have a shortcut
 *        decide the width, its title doesn't.
 * @return Its pixels across, the cells' edges included: the widest entry as
 *         `EntryWidth()` lays it out, rounded to the nearest pixel as a
 *         browser lays the cells, and never fewer than `kit::kMenuWidthMin`.
 */
[[nodiscard]] int MenuWidth(std::span<const MenuEntry> entries);

/**
 * @brief How tall a menu is drawn.
 * @param entries Its entries.
 * @return Its pixels down: the title bar, `kit::kMenuTitle` tall, and each
 *         entry `kit::kRow` tall, plus `kit::kMenuSeparatorHeight` between groups.
 */
[[nodiscard]] int MenuHeight(std::span<const MenuEntry> entries);

/**
 * @brief Finds the entry under a press or hover.
 * @param menu The drawn menu's rectangle, including its title.
 * @param entries The visible entries, in keyboard order.
 * @param pixel Where the pointer is.
 * @return The entry index, or none outside the cells, including in a gap.
 */
[[nodiscard]] std::optional<std::size_t> MenuEntryAt(const Rect &menu, std::span<const MenuEntry> entries, Point pixel);

/**
 * @brief Draws a menu, `MenuWidth()` by `MenuHeight()`.
 * @param canvas Where; what falls outside it is left out.
 * @param top_left Where its title bar's top left pixel goes, any.
 * @param title UTF-8. One wider than the bar is cut with `kEllipsis`.
 * @param entries Its entries, from the top.
 */
void DrawMenu(Canvas &canvas, Point top_left, std::string_view title, std::span<const MenuEntry> entries);

}  // namespace prvsly::nextstep

#endif  // PRVSLY_INTERFACE_NEXTSTEP_MENU_HPP_
