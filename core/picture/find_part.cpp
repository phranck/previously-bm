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

}  // namespace

bool ContainsPart(const Rgb565Area &picture, const Rgb565Area &part) {
  if (!Readable(picture) || !Readable(part) || part.width > picture.width || part.height > picture.height) {
    return false;
  }
  const std::span<const std::uint16_t> first = RowOf(part, 0, 0);
  for (int row = 0; row <= picture.height - part.height; ++row) {
    // Every place in the row where the part's first row begins, and only those within its width.
    const std::span<const std::uint16_t> line = RowOf(picture, row, 0);
    for (auto found = std::ranges::search(line, first); !found.empty(); found = std::ranges::search(found.begin() + 1, line.end(), first.begin(), first.end())) {
      const auto column = static_cast<int>(found.begin() - line.begin());
      if (StandsAt(picture, part, column, row)) {
        return true;
      }
    }
  }
  return false;
}

}  // namespace prvsly
