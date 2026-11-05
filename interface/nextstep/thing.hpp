/**
 * @file thing.hpp
 * @brief One thing on a shelf: its picture in a slot, its name under it, and
 *        the white mark round both while it is the one chosen.
 *
 * As the admin draws `nx-thing` (`admin/interface/nextstep.css`): the picture
 * `kit::kIcon` a side in the middle of its slot, `kit::kSlotTop` of air above
 * it; the name centered on a line of `1.3` times the text's size, with
 * `kit::kNameAir` above and below it. The mark is two shapes that touch: the
 * slot with its top corners rounded and the name with all four rounded, by
 * `kit::kHiliteRadius`, their curves smoothed as WebKit smooths a rounded
 * corner, and the two crooks where the narrower slot meets the name filled
 * with a concave curve of the same radius, drawn hard as WebKit draws the
 * kit's radial gradient there. Every measure is one of the kit's tokens
 * (`prvsly_kit_tokens.hpp`); where the slot and the name stand is the
 * page's layout, which the caller gives.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_NEXTSTEP_THING_HPP_
#define PRVSLY_INTERFACE_NEXTSTEP_THING_HPP_

#include "interface/nextstep/canvas.hpp"

#include "prvsly_kit_pictures.hpp"

#include <string_view>

namespace prvsly::nextstep {

/** @brief Where a thing's two halves stand. */
struct ThingPlace {
  /// The slot the picture sits in, `kit::kSlotW` wide and `kit::kSlotH` and
  /// `kit::kSlotTop` tall in the kit; empty by default.
  Rect slot{};
  /// The name's box, which its half of the mark fills: never narrower than
  /// the slot and the two radii beside it, below the slot and touching it;
  /// empty by default.
  Rect name{};
};

/** @brief What a thing shows. */
struct Thing {
  /// Its picture, `kit::kIcon` a side; none, the default, draws no picture.
  const kit::Picture *picture = nullptr;
  /// Its name, UTF-8, on one line; empty by default.
  std::string_view name{};
  /// Whether it is the one chosen, which draws the white mark round its
  /// picture and its name; `false`, the default, leaves what is under them.
  bool chosen = false;
};

/**
 * @brief Draws a thing.
 * @param canvas Where; what falls outside it is left out.
 * @param place Where its slot and its name stand.
 * @param thing What it shows.
 */
void DrawThing(Canvas &canvas, const ThingPlace &place, const Thing &thing);

}  // namespace prvsly::nextstep

#endif  // PRVSLY_INTERFACE_NEXTSTEP_THING_HPP_
