/**
 * @file dimension_rows.hpp
 * @brief The rows of the NeXTdimension's picture stored into since the copy
 *        last read them.
 *
 * Every store into the board's video memory, by the i860 or by the m68k,
 * goes through Previous's `ND_VRAM::lput`, `wput` or `bput`
 * (`src/dimension/nd_mem.cpp`), because the i860 reaches only the board's
 * RAM in place. `patches/previous/nd_vram_marks.diff` has each of them call
 * `MarkDimensionStore()` after its store, and the board's start call it for
 * the whole video memory once it has cleared it. The copy of the picture
 * (`screen_calls.cpp`) takes the marks and converts only the marked rows
 * (`ScreenCopy::Copy`), so a picture nobody stores into costs nothing to
 * copy. `core/picture/row_marks.hpp` says why no store is lost.
 *
 * There is one set of marks, for the board shown. A store into another
 * board's video memory marks the same rows, which then are converted once
 * more and are otherwise unchanged.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_SCREEN_DIMENSION_ROWS_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_SCREEN_DIMENSION_ROWS_HPP_

#include "emulator/previous/screen/screen_copy.hpp"

#include <cstdint>

namespace prvsly {

/**
 * @brief The marks on the rows of the NeXTdimension's picture; none at the
 *        start.
 * @return The one set, which the copy takes (`screen_calls.cpp`).
 */
ScreenRowMarks &DimensionRows();

/**
 * @brief Marks the rows a store into the NeXTdimension's video memory
 *        reached; the core that stored, after its store.
 *
 * Previous keeps each 32-bit word of the video memory with its bytes in
 * another order, so a store of @p size bytes at @p offset writes bytes of
 * the aligned words that the bytes from @p offset to `offset + size - 1`
 * lie in, and no others. A row is `kDimensionLineBytes` long, a whole number
 * of words, so those are the rows of the bytes from @p offset to
 * `offset + size - 1`. A store of four bytes at a row's last three bytes
 * reaches the next row, and both are marked.
 *
 * @param offset The store's offset in the video memory, as `ND_VRAM`'s put
 *        functions have it after their mask: from `0`. Rows from
 *        `kNextScreenHeight` up are not shown and are not marked.
 * @param size The bytes stored: `4`, `2` or `1` for a store, and the video
 *        memory's size for the board's start; `0` marks nothing.
 */
void MarkDimensionStore(std::uint32_t offset, std::uint32_t size);

}  // namespace prvsly

#endif  // PRVSLY_EMULATOR_PREVIOUS_SCREEN_DIMENSION_ROWS_HPP_
