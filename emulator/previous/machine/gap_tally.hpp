/**
 * @file gap_tally.hpp
 * @brief The gaps between the front end's frames and between its ticks, as
 *        a person feels them: the median, the 99th percentile, the longest
 *        gap and how many reached `kLongGapSeconds`.
 *
 * A stutter or a hang shows in the longest gaps, never in a mean. The front
 * end notes the time of each frame it shows and of each tick on core 1
 * (`emulator/previous/machine/front_end.cpp`), logs each gap of
 * `kLongGapSeconds` and more at once, so its time stands in the log, and
 * logs the figures on a line of their own after the speed line every 10 s.
 * A long frame gap without a long tick gap comes from the NeXT, which drew
 * nothing new; one with it is a stall of core 1.
 *
 * Only the emulator's thread notes and takes. Pure, the host tests
 * (`gap_tally_test.cpp`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_MACHINE_GAP_TALLY_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_MACHINE_GAP_TALLY_HPP_

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace prvsly::machine {

/// A gap that counts as a pause: `0.05` s, three frames at 60 Hz, which a
/// person sees as a stutter.
inline constexpr double kLongGapSeconds = 0.05;

/** @brief The gaps since the last `GapTally::Take()`. */
struct GapFigures {
  /// The gaps; `0` at the start.
  std::uint32_t count = 0;
  /// The median gap in whole milliseconds, up to `GapTally::kBuckets` less
  /// one for a gap that long or longer; `0` without a gap.
  std::uint32_t median_ms = 0;
  /// The 99th percentile in whole milliseconds, likewise; `0` without a gap.
  std::uint32_t p99_ms = 0;
  /// The longest gap in whole milliseconds, however long; `0` without a gap.
  std::uint32_t longest_ms = 0;
  /// The gaps of `kLongGapSeconds` and more; `0` at the start.
  std::uint32_t long_count = 0;
};

/**
 * @brief Tallies the gaps between the times it is given, each rounded to
 *        the nearest millisecond.
 *
 * The first time, and the first after `Restart()`, has no gap before it.
 */
class GapTally {
public:
  /// The buckets, one a millisecond with each gap rounded to the nearest:
  /// `256`, the last for every gap of `255` ms and more, whose length the
  /// longest gap keeps.
  static constexpr std::size_t kBuckets = 256;

  /**
   * @brief Notes a time and tallies its gap to the time before.
   * @param now The time, in seconds, never before the time before.
   * @return The gap in seconds; `std::nullopt` for the first time and the
   *         first after `Restart()`.
   */
  std::optional<double> Note(double now) {
    const std::optional<double> last = m_Last;
    m_Last = now;
    if (!last) {
      return std::nullopt;
    }
    const double gap = now - *last;
    const auto milliseconds = static_cast<std::uint32_t>(std::lround(gap * kMillisecondsPerSecond));
    ++m_Buckets.at(std::min<std::size_t>(milliseconds, kBuckets - 1));
    ++m_Count;
    m_Longest = std::max(m_Longest, milliseconds);
    if (gap >= kLongGapSeconds) {
      ++m_Long;
    }
    return gap;
  }

  /** @brief Forgets the last time, after the NeXT paused or the front end
   *         showed something else, so the next time has no gap. */
  void Restart() { m_Last.reset(); }

  /**
   * @brief The gaps tallied since the last call, which starts the tally anew;
   *        the last time stays, so the next gap counts.
   * @return The figures.
   */
  GapFigures Take() {
    const GapFigures figures{.count = m_Count,
                             .median_ms = Percentile(kMedianPercent),
                             .p99_ms = Percentile(kHighPercent),
                             .longest_ms = m_Longest,
                             .long_count = m_Long};
    m_Buckets.fill(0);
    m_Count = 0;
    m_Longest = 0;
    m_Long = 0;
    return figures;
  }

private:
  /// Milliseconds in a second: `1000`.
  static constexpr double kMillisecondsPerSecond = 1000.0;
  /// The median's percent: `50`.
  static constexpr std::uint64_t kMedianPercent = 50;
  /// The high percentile's percent: `99`.
  static constexpr std::uint64_t kHighPercent = 99;
  /// All of the gaps, in percent: `100`.
  static constexpr std::uint64_t kAllPercent = 100;

  /**
   * @brief The bucket in which a percentile of the gaps falls.
   * @param percent The percentile, `1` to `100`.
   * @return The first bucket by which @p percent of the gaps are counted, in
   *         milliseconds; `0` without a gap.
   */
  [[nodiscard]] std::uint32_t Percentile(std::uint64_t percent) const {
    std::uint64_t counted = 0;
    for (std::size_t bucket = 0; bucket < kBuckets; ++bucket) {
      counted += m_Buckets.at(bucket);
      if (counted != 0 && counted * kAllPercent >= std::uint64_t{m_Count} * percent) {
        return static_cast<std::uint32_t>(bucket);
      }
    }
    return 0;
  }

  std::optional<double> m_Last{};                  ///< The last time noted; none at the start and after `Restart()`.
  std::array<std::uint32_t, kBuckets> m_Buckets{};  ///< The gaps in each millisecond's bucket; all `0` at the start and after each `Take()`.
  std::uint32_t m_Count = 0;                       ///< The gaps; `0` at the start and after each `Take()`.
  std::uint32_t m_Longest = 0;                     ///< The longest gap in milliseconds; `0` at the start and after each `Take()`.
  std::uint32_t m_Long = 0;                        ///< The gaps of `kLongGapSeconds` and more; `0` at the start and after each `Take()`.
};

}  // namespace prvsly::machine

#endif  // PRVSLY_EMULATOR_PREVIOUS_MACHINE_GAP_TALLY_HPP_
