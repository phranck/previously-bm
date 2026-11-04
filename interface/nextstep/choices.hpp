/**
 * @file choices.hpp
 * @brief A row of the kit's choice cells: raised, touching, the chosen one
 *        white.
 *
 * As the admin draws `.choices` and `.choice` (`design/kit/choices.css`):
 * each cell its words between the padding inside the raised edge, never
 * narrower than `kit::kChoiceMin`, its words centered, the cells touching
 * from left to right and each put on pixels edge by edge as a browser lays
 * a row of them out. Every measure is one of the kit's tokens
 * (`prvsly_kit_tokens.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_NEXTSTEP_CHOICES_HPP_
#define PRVSLY_INTERFACE_NEXTSTEP_CHOICES_HPP_

#include "interface/nextstep/canvas.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::nextstep {

/** @brief One cell. */
struct Choice {
  /// Its words, UTF-8; empty by default.
  std::string_view label{};
  /// Whether it is the one chosen, which turns it white; `false` by default.
  bool chosen = false;
};

/**
 * @brief How tall a row of cells is drawn: the same for every row.
 * @return Its pixels down, a line of the kit's text between the padding
 *         and the edge's border: `26`, as WebKit draws it.
 */
[[nodiscard]] int ChoicesHeight();

/**
 * @brief How wide a row of cells is drawn.
 * @param cells The cells.
 * @return Its pixels across, from the first cell's left edge to the last
 *         one's right, as the cells' widths add up and the last edge is put
 *         on a pixel.
 */
[[nodiscard]] int ChoicesWidth(std::span<const Choice> cells);

/**
 * @brief Draws a row of cells.
 * @param canvas Where; what falls outside it is left out.
 * @param top_left Where the first cell's top left pixel goes, any.
 * @param cells The cells, from the left.
 * @param focused The cell the keyboard is at, which draws the ring round
 *        it; none by default.
 */
void DrawChoices(Canvas &canvas, Point top_left, std::span<const Choice> cells, std::optional<std::size_t> focused = std::nullopt);

}  // namespace prvsly::nextstep

#endif  // PRVSLY_INTERFACE_NEXTSTEP_CHOICES_HPP_
