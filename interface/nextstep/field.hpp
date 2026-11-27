/**
 * @file field.hpp
 * @brief A text field of the kit: white, sunken and a line tall, its words
 *        in the interface's face.
 *
 * As the admin draws `input.entry` (`design/kit/field.css`): the sunken
 * edge round the field's white, the words in `--font` at the kit's size on
 * a line of `normal` height between the padding, cut where the field ends,
 * and the keyboard's ring round it while it has the focus. Every measure is
 * one of the kit's tokens (`prvsly_kit_tokens.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_NEXTSTEP_FIELD_HPP_
#define PRVSLY_INTERFACE_NEXTSTEP_FIELD_HPP_

#include "interface/nextstep/canvas.hpp"

#include <cstddef>
#include <optional>
#include <string_view>

namespace prvsly::nextstep {

/**
 * @brief How tall a text field is drawn: the same for every field.
 * @return Its pixels down, its edge included: a line of `normal` height of
 *         TeX Gyre Heros at the kit's size between the padding and the
 *         edge's border, `25` as WebKit draws it.
 */
[[nodiscard]] int FieldHeight();

/** @brief A text field as it stands. */
struct FieldView {
  /// Its words, UTF-8; empty by default.
  std::string_view text{};
  /// What it shows in WebKit's placeholder gray while `text` is empty, as
  /// `input`'s `placeholder` attribute does for an entry of the mockup. UTF-8;
  /// empty, nothing, by default.
  std::string_view placeholder{};
  /// Where the insertion point stands, as the bytes of `text` before it,
  /// from `0` to its size; none, the default, while the field takes no
  /// typing or while the insertion point blinks off. A place inside a
  /// character stands after it.
  std::optional<std::size_t> caret{};
  /// Whether the keyboard is at it, which draws the ring round it; `false`
  /// by default.
  bool focused = false;
};

/**
 * @brief Draws a text field.
 *
 * The insertion point is NeXTSTEP's: one column of black as tall as the
 * field's line, where the next character would begin. Measured in the
 * Workspace's Finder panel on NeXTSTEP 3.3, whose field's line of 15 rows
 * the insertion point fills, one column wide.
 *
 * @param canvas Where; what falls outside it is left out.
 * @param box The field, its edge on its outermost pixels, `FieldHeight()`
 *        tall; its words and its insertion point are cut at its padding.
 * @param field The field.
 */
void DrawField(Canvas &canvas, const Rect &box, const FieldView &field);

}  // namespace prvsly::nextstep

#endif  // PRVSLY_INTERFACE_NEXTSTEP_FIELD_HPP_
