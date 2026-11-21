/**
 * @file flip_pace.hpp
 * @brief Counts how the flips of a double-buffered display fall on its
 *        refreshes: one refresh after the last flip, in the same refresh, or
 *        later.
 *
 * A display shows a flipped buffer from its next refresh on. Where every flip
 * comes one refresh after the one before, each refresh shows a new frame.
 * Two flips in one refresh lose the first frame, which is never on the
 * screen, and a flip more than one refresh after the last leaves a refresh
 * showing the old frame again. The direct display drivers count each flip
 * here with the HVS channel's frame count (`kms::Frames::End()` in
 * `boards/raspberry-pi/display/frames.hpp`), and the front end logs the sums
 * every 10 s (`ReportSpeed` in `emulator/previous/machine/front_end.cpp`).
 *
 * The driver's flips and the front end's report run on different cores, so
 * the sums are atomic. Pure computation, the host tests
 * (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PICTURE_FLIP_PACE_HPP_
#define PRVSLY_CORE_PICTURE_FLIP_PACE_HPP_

#include <atomic>
#include <cstdint>

namespace prvsly {

/** @brief The flips since the last `FlipPace::Take()`, by where they fell. */
struct FlipCounts {
  /// Flips one refresh after the flip before, so that refresh showed a new
  /// frame; `0` at the start.
  std::uint32_t next = 0;
  /// Flips in the same refresh as the flip before, whose frame the screen
  /// never showed; `0` at the start.
  std::uint32_t same = 0;
  /// Flips two or more refreshes after the flip before, so a refresh showed
  /// the old frame again; `0` at the start.
  std::uint32_t later = 0;
};

/**
 * @brief Sorts each flip by the refreshes since the flip before.
 *
 * The first flip, and the first after `Restart()`, has no flip before it and
 * is not counted. A frame count wraps at @p mask, so a gap of a whole wrap or
 * more between two flips counts as the gap less that wrap; a picture that
 * stood still that long is no pace to judge.
 */
class FlipPace {
public:
  /**
   * @brief Counts flips against a frame count that wraps.
   * @param mask The frame count's largest value, one less than a power of
   *        two: `63` on the HVS (`hvs::FrameCountMask`).
   */
  explicit constexpr FlipPace(unsigned mask) : m_nMask(mask) {}

  /**
   * @brief Counts a flip; the display driver's core.
   * @param count The display's frame count as the flip was made, the
   *        refresh still showing the buffer before; `0` to the mask.
   */
  void Note(unsigned count) {
    if (m_bHaveLast) {
      const unsigned refreshes = (count - m_nLast) & m_nMask;
      if (refreshes == 1) {
        m_nNext.fetch_add(1, std::memory_order_relaxed);
      } else if (refreshes == 0) {
        m_nSame.fetch_add(1, std::memory_order_relaxed);
      } else {
        m_nLater.fetch_add(1, std::memory_order_relaxed);
      }
    }
    m_nLast = count;
    m_bHaveLast = true;
  }

  /** @brief Forgets the last flip, after the display showed something else
   *         between, so the next flip is not counted; the driver's core. */
  void Restart() { m_bHaveLast = false; }

  /**
   * @brief The flips counted since the last call, which starts the count
   *        anew; any core.
   * @return The sums.
   */
  FlipCounts Take() {
    return {.next = m_nNext.exchange(0, std::memory_order_relaxed),
            .same = m_nSame.exchange(0, std::memory_order_relaxed),
            .later = m_nLater.exchange(0, std::memory_order_relaxed)};
  }

private:
  unsigned m_nMask;                     ///< The frame count's largest value, from the constructor.
  unsigned m_nLast = 0;                 ///< The frame count at the last flip; `0` at the start.
  bool m_bHaveLast = false;             ///< Whether a flip was counted since the start or `Restart()`; `false` at the start.
  std::atomic<std::uint32_t> m_nNext{0};   ///< Flips one refresh after the last; `0` at the start.
  std::atomic<std::uint32_t> m_nSame{0};   ///< Flips in the last flip's refresh; `0` at the start.
  std::atomic<std::uint32_t> m_nLater{0};  ///< Flips two or more refreshes after the last; `0` at the start.
};

}  // namespace prvsly

#endif  // PRVSLY_CORE_PICTURE_FLIP_PACE_HPP_
