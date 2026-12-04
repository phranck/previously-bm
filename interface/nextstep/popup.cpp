/**
 * @file popup.cpp
 * @brief A pop-up list of the kit: see `popup.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/nextstep/popup.hpp"

#include "core/memory/span_at.hpp"
#include "interface/nextstep/edges.hpp"
#include "interface/nextstep/menu.hpp"
#include "interface/nextstep/text.hpp"

#include "prvsly_kit_tokens.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::nextstep {

namespace {

/// The label's words: the kit's text, regular, as a button's.
constexpr TextStyle kLabelStyle{.weight = Weight::Regular, .size = kit::kTextSize};

/**
 * @brief A fraction put on a whole pixel, as a browser puts a box laid out at
 *        a fraction: to the nearest, a half up.
 * @param value The fraction.
 * @return The pixel.
 */
int ToPixel(float value) { return static_cast<int>(std::lround(value)); }

/**
 * @brief Draws the pop-up mark: its shadow, then the raised box over it, as
 *        `box-shadow` lies under its box.
 * @param canvas Where.
 * @param mark The raised box, `kPopUpMarkWidth` by `kPopUpMarkHeight`.
 * @param disabled Whether the button is disabled, which draws the box's edge
 *        in the dark gray alone, as `.popup-button:disabled .popup-mark`
 *        does.
 */
void DrawMark(Canvas &canvas, const Rect &mark, bool disabled) {
  canvas.Fill({.left = mark.left + kPopUpMarkShadow, .top = mark.top + kPopUpMarkShadow, .width = mark.width, .height = mark.height},
              Color565(kit::kDark));
  if (disabled) {
    canvas.Fill(mark, Color565(kit::kDark));
    canvas.Fill({.left = mark.left + kit::kEdgeBorder,
                 .top = mark.top + kit::kEdgeBorder,
                 .width = mark.width - (kSides * kit::kEdgeBorder),
                 .height = mark.height - (kSides * kit::kEdgeBorder)},
                Color565(kit::kLight));
    return;
  }
  canvas.Fill(mark, Color565(kit::kLight));
  DrawEdge(canvas, mark, Edge::Raised);
}

}  // namespace

void DrawPopUpButton(Canvas &canvas, const Rect &box, const PopUpButton &button) {
  canvas.Fill(box, Color565(kit::kLight));
  DrawEdge(canvas, box, Edge::Raised);
  // The content lies between the edge and the button's padding, which the kit
  // sets `kCapLift` less above and as much more below; the mark ends at its
  // right, the room for its shadow after it, and stands in the middle of its
  // height with that room under it, as `align-items: center` places its
  // margin box.
  const int inset = kit::kEdgeBorder + kit::kButtonPadInline;
  const int content_top = box.top + kit::kEdgeBorder + kit::kButtonPadBlock - kit::kCapLift;
  const int content_height = box.height - (kSides * (kit::kEdgeBorder + kit::kButtonPadBlock));
  const int mark_left = box.left + box.width - inset - kPopUpMarkShadow - kPopUpMarkWidth;
  const float mark_top = static_cast<float>(content_top) +
                         (static_cast<float>(content_height - kPopUpMarkHeight - kPopUpMarkShadow) / static_cast<float>(kSides));
  DrawMark(canvas, {.left = mark_left, .top = ToPixel(mark_top), .width = kPopUpMarkWidth, .height = kPopUpMarkHeight},
           button.disabled);
  // The label as a button's words, its line at the content's top, and cut
  // before the mark where it runs long.
  const TextStyle words{.weight = kLabelStyle.weight, .size = kLabelStyle.size, .color = button.disabled ? kit::kDark : kit::kBlack};
  const auto column = static_cast<float>(box.left + inset);
  const auto line_top = static_cast<float>(content_top);
  const int baseline = BaselineRow({.top = line_top, .height = NormalLineHeight(words)}, words);
  const auto room = static_cast<float>(mark_left) - column;
  const std::size_t fitting = FittingBytes(button.label, words, room);
  const float drawn = DrawText(canvas, {.column = column, .row = baseline}, button.label.substr(0, fitting), words);
  if (fitting < button.label.size()) {
    DrawText(canvas, {.column = column + drawn, .row = baseline}, kEllipsis, words);
  }
}

Rect PopUpListRect(const Rect &button, std::span<const std::string_view> rows, std::size_t chosen, const Rect &room) {
  float widest = 0.0F;
  for (const std::string_view row : rows) {
    widest = std::max(widest, EntryWidth({.text = row}));
  }
  const int width = std::max(button.width, ToPixel(widest));
  const int height = kit::kRow * static_cast<int>(rows.size());
  const auto at = static_cast<int>(std::min(chosen, rows.empty() ? std::size_t{0} : rows.size() - 1));
  const float top = static_cast<float>(button.top) + (static_cast<float>(button.height - kit::kRow) / static_cast<float>(kSides)) -
                    static_cast<float>(at * kit::kRow);
  const int right_most = room.left + room.width - width;
  const int bottom_most = room.top + room.height - height;
  return {.left = std::max(room.left, std::min(button.left, right_most)),
          .top = std::max(room.top, std::min(ToPixel(top), bottom_most)),
          .width = width,
          .height = height};
}

void DrawPopUpList(Canvas &canvas, const Rect &list, std::span<const std::string_view> rows, std::optional<std::size_t> lit) {
  // Text is placed on the width as laid out, the cells on the width as drawn,
  // which for a list are the same.
  const auto right = static_cast<float>(list.left + list.width - kit::kEdgeBorder);
  for (std::size_t row = 0; row < rows.size(); ++row) {
    const Rect cell{.left = list.left, .top = list.top + (kit::kRow * static_cast<int>(row)), .width = list.width, .height = kit::kRow};
    DrawMenuEntry(canvas, cell, right, {.text = At(rows, row), .state = lit == row ? EntryState::Lit : EntryState::Plain});
  }
}

std::optional<std::size_t> PopUpRowAt(const Rect &list, std::size_t rows, Point pixel) {
  if (pixel.column < list.left || pixel.column >= list.left + list.width || pixel.row < list.top) {
    return std::nullopt;
  }
  const auto row = static_cast<std::size_t>((pixel.row - list.top) / kit::kRow);
  return row < rows ? std::optional<std::size_t>{row} : std::nullopt;
}

}  // namespace prvsly::nextstep
