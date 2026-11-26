/**
 * @file menu.cpp
 * @brief A menu of the kit: see `menu.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/nextstep/menu.hpp"

#include "core/memory/span_at.hpp"
#include "interface/nextstep/frame.hpp"
#include "interface/nextstep/text.hpp"

#include "prvsly_kit_tokens.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace prvsly::nextstep {

namespace {

/// An entry's words: the kit's text, regular.
constexpr TextStyle kEntryStyle{.weight = Weight::Regular, .size = kit::kTextSize, .color = kit::kBlack};
/// Its shortcut: the kit's smaller size, regular.
constexpr TextStyle kKeyStyle{.weight = Weight::Regular, .size = kit::kKeySize, .color = kit::kBlack};
/// The title: bold, white on the bar's black.
constexpr TextStyle kTitleStyle{.weight = Weight::Bold, .size = kit::kTextSize, .color = kit::kWhite};

/**
 * @brief How wide a menu is laid out, before its frame is put on pixels.
 * @param entries Its entries.
 * @return Its width to a fraction, the frame included, never below
 *         `kit::kMenuWidthMin`.
 */
float LaidOutWidth(std::span<const MenuEntry> entries) {
  float widest = 0.0F;
  for (const MenuEntry &entry : entries) {
    widest = std::max(widest, TextWidth(entry.text, kEntryStyle) + TextWidth(entry.key, kKeyStyle));
  }
  const auto around = static_cast<float>(kit::kEntryInsetStart + kit::kEntryInsetEnd + (kSides * kit::kFrameLine));
  return std::max(static_cast<float>(kit::kMenuWidthMin), widest + around);
}

/**
 * @brief An entry's words' color.
 * @param state How the entry is drawn.
 * @return `0xRRGGBB`.
 */
std::uint32_t WordsColor(EntryState state) {
  switch (state) {
    case EntryState::Lit:
      return kit::kWhite;
    case EntryState::Disabled:
      return kit::kDark;
    case EntryState::Plain:
      break;
  }
  return kit::kBlack;
}

/**
 * @brief Draws the title bar and its title, cut short where it runs long.
 * @param canvas Where.
 * @param bar The bar, inside the frame.
 * @param title UTF-8.
 */
void DrawTitleBar(Canvas &canvas, const Rect &bar, std::string_view title) {
  canvas.Fill(bar, Color565(kit::kBlack));
  const auto room = static_cast<float>(bar.width - kit::kEntryInsetStart - kit::kEntryInsetEnd);
  const std::size_t fitting = FittingBytes(title, kTitleStyle, room);
  const TextOrigin origin{.column = static_cast<float>(bar.left + kit::kEntryInsetStart),
                          .row = BaselineRow({.top = static_cast<float>(bar.top), .height = kit::kRow}, kTitleStyle)};
  const float drawn = DrawText(canvas, origin, title.substr(0, fitting), kTitleStyle);
  if (fitting < title.size()) {
    DrawText(canvas, {.column = origin.column + drawn, .row = origin.row}, kEllipsis, kTitleStyle);
  }
}

/** @brief Where an entry lies. */
struct EntryPlace {
  Rect row{};        ///< Its row, inside the frame; nothing by default.
  float right = 0;   ///< The menu's inner right edge, to a fraction.
  bool last = false; ///< Whether it is the last, which has no shadow.
};

/**
 * @brief Draws one entry: its edges, its face, its words and its shortcut.
 * @param canvas Where.
 * @param place Where it lies.
 * @param entry The entry.
 */
void DrawEntry(Canvas &canvas, const EntryPlace &place, const MenuEntry &entry) {
  const Rect &row = place.row;
  canvas.Fill(row, Color565(entry.state == EntryState::Lit ? kit::kBlack : kit::kLight));
  canvas.Fill({.left = row.left, .top = row.top, .width = row.width, .height = kit::kEntryHighlight}, Color565(kit::kWhite));
  if (!place.last) {
    const int shadow_top = row.top + row.height - kit::kEntryShadow;
    canvas.Fill({.left = row.left, .top = shadow_top, .width = row.width, .height = kit::kEntryShadow}, Color565(kit::kDark));
    canvas.Fill({.left = row.left, .top = row.top + row.height - kit::kFrameLine, .width = row.width, .height = kit::kFrameLine},
                Color565(kit::kBlack));
  }
  // The words' line is the kit's, centered between the highlight and the
  // padding along the entry's foot, which the last entry keeps too: the
  // shadow and twice the lift that puts the capitals, not the line, in the
  // middle of the face.
  const int padding_bottom = kit::kEntryShadow + (kSides * kit::kCapLift);
  const float line_top =
      static_cast<float>(row.top + kit::kEntryHighlight) +
      (static_cast<float>(kit::kRow - kit::kEntryHighlight - padding_bottom - kit::kLine) / static_cast<float>(kSides));
  const std::uint32_t color = WordsColor(entry.state);
  const TextStyle words{.weight = kEntryStyle.weight, .size = kEntryStyle.size, .color = color};
  const TextStyle key{.weight = kKeyStyle.weight, .size = kKeyStyle.size, .color = color};
  const int baseline = BaselineRow({.top = line_top, .height = kit::kLine}, words);
  DrawText(canvas, {.column = static_cast<float>(row.left + kit::kEntryInsetStart), .row = baseline}, entry.text, words);
  if (!entry.key.empty()) {
    const float column = place.right - static_cast<float>(kit::kEntryInsetEnd) - TextWidth(entry.key, key);
    DrawText(canvas, {.column = column, .row = BaselineRow({.top = line_top, .height = kit::kLine}, key)}, entry.key, key);
  }
}

}  // namespace

int MenuWidth(std::span<const MenuEntry> entries) { return static_cast<int>(std::lround(LaidOutWidth(entries))); }

int MenuHeight(std::span<const MenuEntry> entries) {
  return (kSides * kit::kFrameLine) + (kit::kRow * (1 + static_cast<int>(entries.size())));
}

void DrawMenu(Canvas &canvas, Point top_left, std::string_view title, std::span<const MenuEntry> entries) {
  const Rect frame{.left = top_left.column, .top = top_left.row, .width = MenuWidth(entries), .height = MenuHeight(entries)};
  DrawFrameLine(canvas, frame);
  const int inner_left = frame.left + kit::kFrameLine;
  const int inner_width = frame.width - (kSides * kit::kFrameLine);
  DrawTitleBar(canvas, {.left = inner_left, .top = frame.top + kit::kFrameLine, .width = inner_width, .height = kit::kRow},
               title);
  // Text is placed on the width as laid out, the frame on the width as drawn.
  const float right = static_cast<float>(frame.left) + LaidOutWidth(entries) - static_cast<float>(kit::kFrameLine);
  for (std::size_t index = 0; index < entries.size(); ++index) {
    const int top = frame.top + kit::kFrameLine + (kit::kRow * (1 + static_cast<int>(index)));
    DrawEntry(canvas,
              {.row = {.left = inner_left, .top = top, .width = inner_width, .height = kit::kRow},
               .right = right,
               .last = index + 1 == entries.size()},
              At(entries, index));
  }
}

}  // namespace prvsly::nextstep
