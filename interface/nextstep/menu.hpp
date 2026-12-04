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
 * capitals in the middle of the entry's face as NeXTSTEP's are. The menu is
 * as wide as its widest entry, and never narrower than `kit::kMenuWidthMin`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_NEXTSTEP_MENU_HPP_
#define PRVSLY_INTERFACE_NEXTSTEP_MENU_HPP_

#include "interface/nextstep/canvas.hpp"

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
  /// Its shortcut, UTF-8, at the entry's right at the words' size; empty,
  /// the default, for none.
  std::string_view key{};
  /// How it is drawn; `EntryState::Plain` by default.
  EntryState state = EntryState::Plain;
};

/**
 * @brief How wide one entry is laid out, before its cell is put on pixels.
 * @param entry The entry; its words and shortcut decide the width.
 * @return Its width to a fraction, its cell's edges included: the words and
 *         the shortcut between the entry's insets. A menu is as wide as its
 *         widest entry and a pop-up list's as its widest row (`popup.hpp`).
 */
[[nodiscard]] float EntryWidth(const MenuEntry &entry);

/**
 * @brief Draws one entry: its cell, white where it is lit, its words at the
 *        left and its shortcut at the right.
 * @param canvas Where; what falls outside it is left out.
 * @param cell The cell, `kit::kRow` tall, its raised edge on its outermost
 *        pixels.
 * @param right The inner right edge of the column of cells, to a fraction,
 *        which the shortcut ends at.
 * @param entry The entry.
 */
void DrawMenuEntry(Canvas &canvas, const Rect &cell, float right, const MenuEntry &entry);

/**
 * @brief How wide a menu is drawn.
 * @param entries Its entries; their words and shortcuts decide the width,
 *        its title doesn't.
 * @return Its pixels across, the cells' edges included: the widest entry's
 *         words and shortcut between their insets, rounded to the nearest
 *         pixel as a browser lays the cells, and never fewer than
 *         `kit::kMenuWidthMin`.
 */
[[nodiscard]] int MenuWidth(std::span<const MenuEntry> entries);

/**
 * @brief How tall a menu is drawn.
 * @param entries Its entries.
 * @return Its pixels down: the title bar, `kit::kMenuTitle` tall, and each
 *         entry `kit::kRow` tall.
 */
[[nodiscard]] int MenuHeight(std::span<const MenuEntry> entries);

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
