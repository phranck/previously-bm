/**
 * @file menu.cpp
 * @brief A menu of the kit: see `menu.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/nextstep/menu.hpp"

#include "core/memory/span_at.hpp"
#include "interface/nextstep/edges.hpp"
#include "interface/nextstep/text.hpp"

#include "prvsly_kit_tokens.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace prvsly::nextstep {

namespace {

/// An entry's words and its shortcut: the kit's text, regular, both at its
/// size.
constexpr TextStyle kEntryStyle{.weight = Weight::Regular, .size = kit::kTextSize, .color = kit::kBlack};
/// The title: bold, white on the bar's black.
constexpr TextStyle kTitleStyle{.weight = Weight::Bold, .size = kit::kTextSize, .color = kit::kWhite};

/**
 * @brief How wide a menu is laid out, before its cells are put on pixels.
 * @param entries Its entries.
 * @return Its width to a fraction, the cells' edges included, never below
 *         `kit::kMenuWidthMin`.
 */
float LaidOutWidth(std::span<const MenuEntry> entries) {
  float widest = static_cast<float>(kit::kMenuWidthMin);
  for (const MenuEntry &entry : entries) {
    widest = std::max(widest, EntryWidth(entry));
  }
  return widest;
}

/**
 * @brief Measures the gap before a visible command.
 * @param entries The visible commands in keyboard order.
 * @param index The command's zero-based position in entries.
 * @return The kit separator height at a group boundary, zero elsewhere.
 */
int GapBefore(std::span<const MenuEntry> entries, std::size_t index) {
  return index != 0 && At(entries, index).starts_group ? kit::kMenuSeparatorHeight : 0;
}

/**
 * @brief Continues the raised cells' sides through the gap without horizontal edges.
 * @param canvas The menu's drawing surface.
 * @param gap The full-width strip between adjacent groups.
 */
void DrawSeparator(Canvas &canvas, const Rect &gap) {
  canvas.Fill(gap, Color565(kit::kMenuSeparatorFace));
  Canvas sides = canvas.Clipped(gap);
  DrawEdge(sides, {.left = gap.left, .top = gap.top - kEdgeLines, .width = gap.width, .height = gap.height + (kSides * kEdgeLines)},
           Edge::Raised);
}

/**
 * @brief An entry's words' color.
 * @param state How the entry is drawn.
 * @return `0xRRGGBB`: dark gray for a disabled entry, black for every other,
 *         the lit one included.
 */
std::uint32_t WordsColor(EntryState state) { return state == EntryState::Disabled ? kit::kDark : kit::kBlack; }

/**
 * @brief Draws one cell of a menu: its face and the raised edge round it,
 *        as the kit lays `--raised` round the title and each entry.
 * @param canvas Where.
 * @param cell The cell, its edge on its outermost pixels.
 * @param face The face's color, `0xRRGGBB`.
 */
void DrawCell(Canvas &canvas, const Rect &cell, std::uint32_t face) {
  canvas.Fill(cell, Color565(face));
  DrawEdge(canvas, cell, Edge::Raised);
}

/**
 * @brief Draws the title's cell and its title, cut short where it runs long.
 * @param canvas Where.
 * @param cell The cell, `kit::kMenuTitle` rows tall.
 * @param title UTF-8.
 */
void DrawTitle(Canvas &canvas, const Rect &cell, std::string_view title) {
  DrawCell(canvas, cell, kit::kBlack);
  const auto room = static_cast<float>(cell.width - (kSides * kit::kEdgeBorder) - kit::kEntryInsetStart - kit::kEntryInsetEnd);
  const std::size_t fitting = FittingBytes(title, kTitleStyle, room);
  // The line is as tall as the bar's black and starts right under the
  // edge's white line, as the kit sets it.
  const TextOrigin origin{
      .column = static_cast<float>(cell.left + kit::kEdgeBorder + kit::kEntryInsetStart),
      .row = BaselineRow({.top = static_cast<float>(cell.top + kit::kEdgeBorder), .height = kit::kTitleBar}, kTitleStyle)};
  const float drawn = DrawText(canvas, origin, title.substr(0, fitting), kTitleStyle);
  if (fitting < title.size()) {
    DrawText(canvas, {.column = origin.column + drawn, .row = origin.row}, kEllipsis, kTitleStyle);
  }
}

}  // namespace

float EntryWidth(const MenuEntry &entry) {
  // An entry with a shortcut holds the kit's box for it after its words: the
  // gap as the box's padding and the column as its width, whatever the letter
  // is. An entry without one has no such box.
  const int shortcut = entry.key.empty() ? 0 : kit::kShortcutGap + kit::kShortcutColumn;
  const auto around = static_cast<float>(kit::kEntryInsetStart + shortcut + kit::kEntryInsetEnd + (kSides * kit::kEdgeBorder));
  return TextWidth(entry.text, kEntryStyle) + around;
}

void DrawMenuEntry(Canvas &canvas, const Rect &cell, float right, const MenuEntry &entry) {
  DrawCell(canvas, cell, entry.state == EntryState::Lit ? kit::kWhite : kit::kLight);
  // The words' line is the kit's, centered between the edge's top line and
  // the padding along the cell's foot: the edge's inner line and twice the
  // lift that puts the capitals, not the line, in the middle of the face.
  const int padding_bottom = kit::kEdgeBorder + (kSides * kit::kCapLift);
  const float line_top = static_cast<float>(cell.top + kit::kEdgeBorder) +
                         (static_cast<float>(kit::kRow - (kSides * kit::kEdgeBorder) - padding_bottom - kit::kLine) /
                          static_cast<float>(kSides));
  const TextStyle words{.weight = kEntryStyle.weight, .size = kEntryStyle.size, .color = WordsColor(entry.state)};
  const int baseline = BaselineRow({.top = line_top, .height = kit::kLine}, words);
  DrawText(canvas, {.column = static_cast<float>(cell.left + kit::kEdgeBorder + kit::kEntryInsetStart), .row = baseline}, entry.text,
           words);
  if (!entry.key.empty()) {
    // The shortcut's column ends where the entry's end inset begins, and the
    // letter's advance is centered on the column's middle, as the kit's
    // `nx-menu-item .key` centers it, so a letter wider than the column runs
    // over both its sides alike.
    const float middle = right - static_cast<float>(kit::kEntryInsetEnd) - (static_cast<float>(kit::kShortcutColumn) / static_cast<float>(kSides));
    const float column = middle - (TextWidth(entry.key, words) / static_cast<float>(kSides));
    DrawText(canvas, {.column = column, .row = baseline}, entry.key, words);
  }
}

int MenuWidth(std::span<const MenuEntry> entries) { return static_cast<int>(std::lround(LaidOutWidth(entries))); }

int MenuHeight(std::span<const MenuEntry> entries) {
  int height = kit::kMenuTitle;
  for (std::size_t index = 0; index < entries.size(); ++index) {
    height += GapBefore(entries, index) + kit::kRow;
  }
  return height;
}

std::optional<std::size_t> MenuEntryAt(const Rect &menu, std::span<const MenuEntry> entries, Point pixel) {
  if (pixel.column < menu.left || pixel.column >= menu.left + menu.width || pixel.row >= menu.top + menu.height) {
    return std::nullopt;
  }
  int top = menu.top + kit::kMenuTitle;
  for (std::size_t index = 0; index < entries.size(); ++index) {
    top += GapBefore(entries, index);
    if (pixel.row < top) {
      return std::nullopt;
    }
    top += kit::kRow;
    if (pixel.row < top) {
      return index;
    }
  }
  return std::nullopt;
}

void DrawMenu(Canvas &canvas, Point top_left, std::string_view title, std::span<const MenuEntry> entries) {
  const int width = MenuWidth(entries);
  DrawTitle(canvas, {.left = top_left.column, .top = top_left.row, .width = width, .height = kit::kMenuTitle}, title);
  // Text is placed on the width as laid out, the cells on the width as drawn.
  const float right = static_cast<float>(top_left.column) + LaidOutWidth(entries) - static_cast<float>(kit::kEdgeBorder);
  int top = top_left.row + kit::kMenuTitle;
  for (std::size_t index = 0; index < entries.size(); ++index) {
    const int gap = GapBefore(entries, index);
    if (gap > 0) {
      DrawSeparator(canvas, {.left = top_left.column, .top = top, .width = width, .height = gap});
      top += gap;
    }
    DrawMenuEntry(canvas, {.left = top_left.column, .top = top, .width = width, .height = kit::kRow}, right, At(entries, index));
    top += kit::kRow;
  }
}

}  // namespace prvsly::nextstep
