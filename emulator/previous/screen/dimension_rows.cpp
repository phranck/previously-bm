/**
 * @file dimension_rows.cpp
 * @brief The rows of the NeXTdimension's picture stored into: see
 *        `dimension_rows.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/screen/dimension_rows.hpp"

#include <algorithm>
#include <cstddef>

namespace prvsly {

namespace {

/// The marks: one set for the board shown, which the i860's or the m68k's
/// core marks and the emulator's thread takes; none at the start.
ScreenRowMarks s_Rows;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): shared between the cores, see above

}  // namespace

ScreenRowMarks &DimensionRows() { return s_Rows; }

void MarkDimensionStore(std::uint32_t offset, std::uint32_t size) {
  if (size == 0) {
    return;
  }
  const std::size_t first = offset / kDimensionLineBytes;
  const std::size_t last = std::min((std::size_t{offset} + size - 1) / kDimensionLineBytes, kNextScreenHeight - 1);
  for (std::size_t row = first; row <= last; ++row) {
    s_Rows.Set(row);
  }
}

}  // namespace prvsly
