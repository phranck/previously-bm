/**
 * @file group.hpp
 * @brief A titled group of the kit: a groove round its parts with its name
 *        set into the top of it.
 *
 * As the admin draws `fieldset.group` (`design/kit/group.css`): the groove
 * from half a line below the group's top, the name centered over it on a
 * line of the kit's text with the window's gray behind it, so the groove
 * stops short of the name by the title's gap, and the parts in from the
 * groove by the group's padding. Every measure is one of the kit's tokens
 * (`prvsly_kit_tokens.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_NEXTSTEP_GROUP_HPP_
#define PRVSLY_INTERFACE_NEXTSTEP_GROUP_HPP_

#include "interface/nextstep/canvas.hpp"

#include <string_view>

namespace prvsly::nextstep {

/**
 * @brief Where a group's parts go.
 * @param box The group, as `DrawGroup()` takes it.
 * @return The rectangle inside the groove and the padding, below the name.
 */
[[nodiscard]] Rect GroupContent(const Rect &box);

/**
 * @brief Draws a group's groove and name; its parts are drawn after it,
 *        into `GroupContent()`.
 * @param canvas Where; what falls outside it is left out.
 * @param box The group: its name's line at its top, the groove from half
 *        that line down to its foot.
 * @param title Its name, UTF-8.
 */
void DrawGroup(Canvas &canvas, const Rect &box, std::string_view title);

}  // namespace prvsly::nextstep

#endif  // PRVSLY_INTERFACE_NEXTSTEP_GROUP_HPP_
