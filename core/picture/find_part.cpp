/**
 * @file find_part.cpp
 * @brief A part found in a picture: see `find_part.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/picture/find_part.hpp"

#include <algorithm>
#include <cstddef>
#include <span>

namespace prvsly {

namespace {

/**
 * @brief Whether an area's pixels hold every row it names.
 * @param area The area.
 * @return `true` where its sides are `1` or more, its pitch is at least its
 *         width, and its pixels reach the last row's last column.
 */
bool Readable(const Rgb565Area &area) {
  if (area.width <= 0 || area.height <= 0 || area.pitch < static_cast<std::size_t>(area.width)) {
    return false;
  }
  const auto width = static_cast<std::size_t>(area.width);
  return area.pixels.size() >= width && static_cast<std::size_t>(area.height - 1) <= (area.pixels.size() - width) / area.pitch;
}

/**
 * @brief One row of an area, its `width` pixels from a column on.
 * @param area The area, readable.
 * @param row The row, from `0` to `height` less one.
 * @param column The first column, from `0` to `width`.
 * @return The pixels from @p column to the row's end.
 */
std::span<const std::uint16_t> RowOf(const Rgb565Area &area, int row, int column) {
  return area.pixels.subspan((static_cast<std::size_t>(row) * area.pitch) + static_cast<std::size_t>(column),
                             static_cast<std::size_t>(area.width - column));
}

/**
 * @brief Whether the part stands in the picture with its top left pixel at a
 *        place.
 * @param picture The picture, readable.
 * @param part The part, readable, and inside the picture at that place.
 * @param column The place's column.
 * @param row Its row.
 * @return `true` if every row matches.
 */
bool StandsAt(const Rgb565Area &picture, const Rgb565Area &part, int column, int row) {
  for (int down = 0; down < part.height; ++down) {
    const std::span<const std::uint16_t> wanted = RowOf(part, down, 0);
    if (!std::ranges::equal(wanted, RowOf(picture, row + down, column).first(wanted.size()))) {
      return false;
    }
  }
  return true;
}

/**
 * @brief How often a row's pixels change from one column to the next.
 * @param pixels The row's pixels.
 * @return The changes, from `0` for a row of one color.
 */
int ChangesOf(std::span<const std::uint16_t> pixels) {
  int changes = 0;
  // Each pixel that differs from the next is one change, and the next search
  // starts at the pixel after it.
  for (auto change = std::ranges::adjacent_find(pixels, std::ranges::not_equal_to{}); change != pixels.end();
       change = std::ranges::adjacent_find(change + 1, pixels.end(), std::ranges::not_equal_to{})) {
    ++changes;
  }
  return changes;
}

}  // namespace

PartAnchor AnchorOf(const Rgb565Area &part) {
  if (!Readable(part)) {
    return {};
  }
  PartAnchor anchor{};
  int most = 0;
  for (int row = 0; row < part.height; ++row) {
    const int changes = ChangesOf(RowOf(part, row, 0));
    if (changes > most) {
      most = changes;
      anchor.row = row;
    }
  }
  const std::span<const std::uint16_t> pixels = RowOf(part, anchor.row, 0);
  const auto change = std::ranges::adjacent_find(pixels, std::ranges::not_equal_to{});
  anchor.column = change == pixels.end() ? 0 : static_cast<int>(change - pixels.begin());
  return anchor;
}

bool ContainsPart(const Rgb565Area &picture, const Rgb565Area &part) {
  if (!Readable(picture) || !Readable(part) || part.width > picture.width || part.height > picture.height) {
    return false;
  }
  const PartAnchor anchor = AnchorOf(part);
  // The anchor row from its first change on. A place found at an offset in a
  // picture row taken from the same column is the part's left column there,
  // and the shorter rows on both sides keep every such place within the
  // picture's width.
  const std::span<const std::uint16_t> wanted = RowOf(part, anchor.row, anchor.column);
  for (int row = anchor.row; row <= picture.height - part.height + anchor.row; ++row) {
    const std::span<const std::uint16_t> line = RowOf(picture, row, anchor.column);
    for (auto found = std::ranges::search(line, wanted); !found.empty();
         found = std::ranges::search(found.begin() + 1, line.end(), wanted.begin(), wanted.end())) {
      const auto column = static_cast<int>(found.begin() - line.begin());
      if (StandsAt(picture, part, column, row - anchor.row)) {
        return true;
      }
    }
  }
  return false;
}

}  // namespace prvsly
