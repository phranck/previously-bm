/**
 * @file field.cpp
 * @brief A text field of the kit: see `field.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/nextstep/field.hpp"

#include "core/text/utf8.hpp"
#include "interface/nextstep/edges.hpp"
#include "interface/nextstep/frame.hpp"
#include "interface/nextstep/text.hpp"

#include "prvsly_kit_tokens.hpp"

#include <cmath>
#include <cstdint>

namespace prvsly::nextstep {

namespace {

/// A field's words: Inconsolata at the kit's size, in black.
constexpr TextStyle kFieldStyle{.size = kit::kTextSize, .color = kit::kBlack, .family = Family::Mono};
/// A placeholder's gray: `0xA9A9A9`, which WebKit gives `::placeholder`
/// (its `getComputedStyle()` reads `rgb(169, 169, 169)`), since the kit sets
/// none of its own.
constexpr std::uint32_t kPlaceholderGray = 0xA9A9A9U;
/// A placeholder's words: the field's, in that gray.
constexpr TextStyle kPlaceholderStyle{.size = kit::kTextSize, .color = kPlaceholderGray, .family = Family::Mono};
/// From a field's outer edge to its words above and below: the edge's border
/// and the padding.
constexpr int kInsetBlock = kit::kEdgeBorder + kit::kFieldPadBlock;
/// From a field's outer edge to its words either side, likewise.
constexpr int kInsetInline = kit::kEdgeBorder + kit::kFieldPadInline;
/// The insertion point's width: `1` column, NeXTSTEP's, which the kit states
/// nowhere because a browser draws its own.
constexpr int kInsertionPointWidth = 1;

/**
 * @brief The bytes before the insertion point, on a character's boundary.
 * @param text The words.
 * @param caret The bytes asked for, any.
 * @return The fewest whole characters' bytes that reach @p caret, at most
 *         the whole text.
 */
std::size_t Boundary(std::string_view text, std::size_t caret) {
  std::size_t bytes = 0;
  while (bytes < caret && bytes < text.size()) {
    bytes += NextCodePoint(text.substr(bytes)).bytes;
  }
  return bytes;
}

}  // namespace

int FieldHeight() { return NormalLineHeight(kFieldStyle) + (kSides * kInsetBlock); }

void DrawField(Canvas &canvas, const Rect &box, const FieldView &field) {
  canvas.Fill(box, Color565(kit::kWhite));
  DrawEdge(canvas, box, Edge::Sunken);
  const Rect words{.left = box.left + kInsetInline,
                   .top = box.top + kInsetBlock,
                   .width = box.width - (kSides * kInsetInline),
                   .height = box.height - (kSides * kInsetBlock)};
  Canvas inside = canvas.Clipped(words);
  const int line = NormalLineHeight(kFieldStyle);
  const bool placeholder = field.text.empty();
  DrawText(inside,
           {.column = static_cast<float>(words.left),
            .row = BaselineRow({.top = static_cast<float>(words.top), .height = line}, kFieldStyle)},
           placeholder ? field.placeholder : field.text, placeholder ? kPlaceholderStyle : kFieldStyle);
  if (field.caret) {
    const float before = TextWidth(field.text.substr(0, Boundary(field.text, *field.caret)), kFieldStyle);
    const auto column = static_cast<int>(std::lround(static_cast<float>(words.left) + before));
    inside.Fill({.left = column, .top = words.top, .width = kInsertionPointWidth, .height = line}, Color565(kit::kBlack));
  }
  if (field.focused) {
    DrawFocusRing(canvas, box);
  }
}

}  // namespace prvsly::nextstep
