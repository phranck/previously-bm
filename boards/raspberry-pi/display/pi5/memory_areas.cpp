/**
 * @file memory_areas.cpp
 * @brief The stretches of an HVS memory in use: see `memory_areas.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/display/pi5/memory_areas.hpp"

#include <cstdint>
#include <optional>
#include <span>

namespace kms {

void MemoryAreas::Add(const Area &area) {
  if (m_nCount < m_Areas.size()) {
    m_Areas.at(m_nCount++) = area;
  }
}

namespace {

/// The handles one 32-bit mask of handles in use can hold: `32`.
constexpr unsigned kMaskHandles = 32;

/**
 * @brief Whether two areas share a unit; touching is not sharing, and an area
 *        of size `0` shares none.
 * @param first One area.
 * @param second The other.
 * @return `true` if they share a unit; `false` otherwise.
 */
bool Share(const Area &first, const Area &second) {
  return first.size != 0 && second.size != 0 && first.base < second.base + second.size &&
         second.base < first.base + first.size;
}

}  // namespace

bool MemoryAreas::Overlaps(const Area &area) const { return OverlapsAny(area, {}); }

bool MemoryAreas::OverlapsAny(const Area &area, std::span<const Area> taken) const {
  for (const Area &used : std::span(m_Areas).first(m_nCount)) {
    if (Share(area, used)) {
      return true;
    }
  }
  for (const Area &other : taken) {
    if (Share(area, other)) {
      return true;
    }
  }
  return false;
}

std::optional<unsigned> MemoryAreas::FindFree(unsigned size, std::span<const Area> taken) const {
  std::optional<unsigned> best;
  // The top, then just below each area noted or taken.
  const auto try_below = [&](unsigned end) {
    if (end < size || end > m_nTotal) {
      return;
    }
    const Area candidate{.base = end - size, .size = size};
    if (!OverlapsAny(candidate, taken) && (!best || candidate.base > *best)) {
      best = candidate.base;
    }
  };
  for (const Area &used : std::span(m_Areas).first(m_nCount)) {
    try_below(used.base);
  }
  for (const Area &other : taken) {
    try_below(other.base);
  }
  try_below(m_nTotal);
  return best;
}

std::optional<unsigned> MemoryAreas::FirstClear(std::span<const unsigned> bases, unsigned size,
                                                std::span<const Area> taken) const {
  for (const unsigned base : bases) {
    if (base <= m_nTotal && size <= m_nTotal - base && !OverlapsAny({.base = base, .size = size}, taken)) {
      return base;
    }
  }
  return std::nullopt;
}

std::optional<unsigned> HighestFreeHandle(std::uint32_t used, unsigned handles) {
  for (unsigned handle = handles < kMaskHandles ? handles : kMaskHandles; handle-- > 0;) {
    if ((used & (std::uint32_t{1} << handle)) == 0) {
      return handle;
    }
  }
  return std::nullopt;
}

}  // namespace kms
