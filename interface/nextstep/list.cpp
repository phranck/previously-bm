/**
 * @file list.cpp
 * @brief A selection list of the kit: see `list.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/nextstep/list.hpp"

#include "core/memory/span_at.hpp"
#include "interface/nextstep/frame.hpp"
#include "interface/nextstep/text.hpp"

#include "prvsly_kit_tokens.hpp"

namespace prvsly::nextstep {

Rect ListRow(const Rect &box, std::size_t index, int scrolled) {
  return {.left = box.left,
          .top = box.top - scrolled + (kit::kListRow * static_cast<int>(index)),
          .width = box.width,
          .height = kit::kListRow};
}

TextLine ListRowLine(const Rect &row) {
  return {.top = static_cast<float>(row.top) +
                 (static_cast<float>(row.height - (kSides * kit::kCapLift) - kit::kLine) / static_cast<float>(kSides)),
          .height = kit::kLine};
}

void DrawList(Canvas &canvas, const Rect &box, const ListView &list) {
  canvas.Fill(box, Color565(kit::kLight));
  Canvas inside = canvas.Clipped(box);
  const TextStyle style{};
  for (std::size_t index = 0; index < list.rows.size(); ++index) {
    const Rect row = ListRow(box, index, list.scrolled);
    if (list.chosen == index) {
      inside.Fill(row, Color565(kit::kWhite));
    }
    DrawText(inside,
             {.column = static_cast<float>(box.left + kit::kListInset), .row = BaselineRow(ListRowLine(row), style)},
             At(list.rows, index), style);
  }
  if (list.focused) {
    DrawFocusRing(canvas, box);
  }
}

}  // namespace prvsly::nextstep
