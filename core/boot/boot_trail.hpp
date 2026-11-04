/**
 * @file boot_trail.hpp
 * @brief The speed streaks the boot screen's board draws behind it: the
 *        board smeared towards the left.
 *
 * The streaks are the board laid down again and again, each copy one step
 * further left and weaker than the last, as a thing moving sideways leaves
 * itself on film. previous.li's `site/hero.py` smears the board so for the
 * page and the boot picture Linux shows, and this smears it the same way, so
 * the boot screen's streaks are that page's. The boot screen squeezes them
 * to the share its speed gives them each frame (`boot_motion.hpp`).
 *
 * A pixel is `0xAARRGGBB`, its opacity in the top byte, as the kit's
 * pictures are (`prvsly_kit_pictures.hpp`). Knows nothing of a board, so
 * `boot_trail_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_BOOT_BOOT_TRAIL_HPP_
#define PRVSLY_CORE_BOOT_BOOT_TRAIL_HPP_

#include "core/memory/heap_array.hpp"

#include <cstdint>
#include <span>

namespace prvsly::boot {

/// The trail's width in the board's: `2`. It reaches one board width beyond
/// the board, as `site/hero.py`'s `STREAK` reach of `1.0` has it, and lies
/// under the board for the other.
inline constexpr int kTrailWidths = 2;
/// The copies laid down: `160`, as `site/hero.py`'s `STREAK` has them.
inline constexpr int kStreakCopies = 160;
/// How fast each copy weakens along the way: `1.6`, `site/hero.py`'s
/// falloff. A copy weighs `(1 - its share of the way)` to this power, so the
/// last one weighs nothing and the trail has faded out where it ends.
inline constexpr double kStreakFalloff = 1.6;

/**
 * @brief Smears a board into its streaks.
 * @param board The board's pixels, row after row, each `0xAARRGGBB`.
 * @param width The board's columns, from `1` up.
 * @param height Its rows, from `1` up.
 * @param trail Where the trail goes: `kTrailWidths * width` columns by `height` rows,
 *        row after row, each pixel `0xAARRGGBB`, the board's colors as bands
 *        in the order they stand in, fading out towards the left. Its right
 *        half lies under the board where it stands, so the streaks a board
 *        drawn over it leaves showing are the left half.
 * @return `true` with the trail made; `false` for sides below `1`, pixels
 *         that aren't `width` times `height`, or without the memory, and
 *         @p trail is empty then.
 */
bool Trail(std::span<const std::uint32_t> board, int width, int height, HeapArray<std::uint32_t> &trail);

}  // namespace prvsly::boot

#endif  // PRVSLY_CORE_BOOT_BOOT_TRAIL_HPP_
