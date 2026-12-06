/**
 * @file memory_areas.hpp
 * @brief Stretches of one of the HVS's memories that the firmware's lists
 *        use, and a free stretch clear of them.
 *
 * The memories are display list words, line buffer memory and, on the
 * BCM2712, prefetch units. The kernel's own plane takes what the firmware's
 * lists leave, and, with a picture on each HDMI output, what the other
 * output's plane leaves. Both boards' `Hvs` use it (`pi4/hvs_output.hpp`,
 * `pi5/hvs_output.hpp`).
 *
 * Pure computation, the host tests (`display_test.cpp`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_MEMORY_AREAS_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_MEMORY_AREAS_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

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
   * @param total The memory's units: `4096` list words; on the BCM2712
   *        `1024` prefetch units or `1024` line buffer blocks, on the BCM2711
   *        `61440` line buffer words.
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
   * At the top of the memory, or just below one of the areas in use or
   * taken: the firmware's allocations start at the bottom, and not all may
   * be noted.
   *
   * @param size The stretch's units.
   * @param taken Areas kept clear of as well, beside those noted: what the
   *        other HDMI output's plane uses (`PairedHvs::Paired()`); none by
   *        default. An area of size `0` takes nothing.
   * @return Its first unit, or `std::nullopt` if there is no room, and the
   *         plane then isn't shown.
   */
  [[nodiscard]] std::optional<unsigned> FindFree(unsigned size, std::span<const Area> taken = {}) const;

  /**
   * @brief The first of several places a stretch of a size may start that
   *        is clear of the areas noted and of those taken.
   * @param bases Where it may start, tried in order: `ListRegion::kBases`.
   * @param size The stretch's units: `ListRegion::kWords`.
   * @param taken Areas kept clear of as well: the other HDMI output's list
   *        region; none when there is no other output.
   * @return The base, or `std::nullopt` if none is clear, and the HVS
   *         channel then isn't taken over.
   */
  [[nodiscard]] std::optional<unsigned> FirstClear(std::span<const unsigned> bases, unsigned size,
                                                   std::span<const Area> taken) const;

private:
  /**
   * @brief Whether an area overlaps one noted or one taken.
   * @param area The area.
   * @param taken The areas taken beside those noted.
   * @return `true` if it shares a unit with either; `false` otherwise.
   */
  [[nodiscard]] bool OverlapsAny(const Area &area, std::span<const Area> taken) const;

  /// The most areas noted: `8`. An area past them is left out, which
  /// `FindFree()` allows for by taking the highest stretch.
  static constexpr std::size_t kMaxAreas = 8;

  unsigned m_nTotal;                     ///< The memory's units, from the constructor.
  std::array<Area, kMaxAreas> m_Areas{}; ///< The areas noted; none at the start.
  std::size_t m_nCount = 0;              ///< How many, `0` to `8`; `0` at the start.
};

/// The prefetch handles a mask of handles in use holds, one bit each: `32`,
/// as many as the HVS has (`hvs::UpmHandles`, which `Hvs` checks against it).
inline constexpr unsigned kHandleMaskHandles = 32;

/**
 * @brief The highest prefetch handle not in use.
 * @param used The handles in use, one bit each, bit `n` for handle `n`: the
 *        firmware's lists' and the other HDMI output's.
 * @return The handle, from `0` to `kHandleMaskHandles` less one;
 *         `std::nullopt` if all are in use, and the HVS channel then isn't
 *         taken over.
 */
[[nodiscard]] std::optional<unsigned> HighestFreeHandle(std::uint32_t used);

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_MEMORY_AREAS_HPP_
