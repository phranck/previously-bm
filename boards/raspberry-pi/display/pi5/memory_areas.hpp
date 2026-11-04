/**
 * @file memory_areas.hpp
 * @brief Stretches of one of the BCM2712 HVS's memories that the
 *        firmware's lists use, and a free stretch clear of them.
 *
 * The memories are display list words, prefetch units and line buffer
 * blocks; the kernel's own plane takes what the firmware's lists leave.
 * The Pi 5's `Hvs` keeps one of each (`hvs_output.hpp`).
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_MEMORY_AREAS_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_MEMORY_AREAS_HPP_

#include <array>
#include <cstddef>
#include <optional>

namespace kms {

/** @brief A stretch of a memory. */
struct Area {
  unsigned base = 0;             ///< Its first unit, from `0`; `0` by default.
  unsigned size = 0;             ///< Its units; `0`, none, by default.
};

/** @brief The stretches of one memory that are in use. */
class MemoryAreas {
public:
  /**
   * @brief A memory with nothing noted in it.
   * @param total The memory's units: `4096` list words, `1024` prefetch units
   *        or `1024` line buffer blocks.
   */
  explicit MemoryAreas(unsigned total) : m_nTotal(total) {}

  /** @brief Forgets every area, as `Hvs::Attach()` starts reading the lists. */
  void Clear() { m_nCount = 0; }

  /**
   * @brief Notes an area as used.
   *
   * The firmware's lists use only a few; past the first eight
   * (`kMaxAreas`) they aren't noted.
   *
   * @param area The area.
   */
  void Add(const Area &area);

  /**
   * @brief Whether an area overlaps one in use.
   * @param area The area.
   * @return `true` if it shares a unit with one noted; touching is not
   *         overlapping. `false` otherwise.
   */
  [[nodiscard]] bool Overlaps(const Area &area) const;

  /**
   * @brief The highest free stretch of a size.
   *
   * At the top of the memory, or just below one of the areas in use: the
   * firmware's allocations start at the bottom, and not all may be noted.
   *
   * @param size The stretch's units.
   * @return Its first unit, or `std::nullopt` if there is no room, and the
   *         plane then isn't shown.
   */
  [[nodiscard]] std::optional<unsigned> FindFree(unsigned size) const;

private:
  /// The most areas noted: `8`. An area past them is left out, which
  /// `FindFree()` allows for by taking the highest stretch.
  static constexpr std::size_t kMaxAreas = 8;

  unsigned m_nTotal;                     ///< The memory's units, from the constructor.
  std::array<Area, kMaxAreas> m_Areas{}; ///< The areas noted; none at the start.
  std::size_t m_nCount = 0;              ///< How many, `0` to `8`; `0` at the start.
};

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_MEMORY_AREAS_HPP_
