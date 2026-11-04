/**
 * @file memory_areas.cpp
 * @brief The stretches of an HVS memory in use: see `memory_areas.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/display/pi5/memory_areas.hpp"

#include <span>

namespace kms {

void MemoryAreas::Add(const Area &area) {
  if (m_nCount < m_Areas.size()) {
    m_Areas.at(m_nCount++) = area;
  }
}

bool MemoryAreas::Overlaps(const Area &area) const {
  for (const Area &used : std::span(m_Areas).first(m_nCount)) {
    if (area.base < used.base + used.size && used.base < area.base + area.size) {
      return true;
    }
  }
  return false;
}

std::optional<unsigned> MemoryAreas::FindFree(unsigned size) const {
  std::optional<unsigned> best;
  // The top, then just below each area.
  const auto try_below = [&](unsigned end) {
    if (end < size || end > m_nTotal) {
      return;
    }
    const Area candidate{.base = end - size, .size = size};
    if (!Overlaps(candidate) && (!best || candidate.base > *best)) {
      best = candidate.base;
    }
  };
  for (const Area &used : std::span(m_Areas).first(m_nCount)) {
    try_below(used.base);
  }
  try_below(m_nTotal);
  return best;
}

}  // namespace kms
