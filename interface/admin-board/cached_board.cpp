/**
 * @file cached_board.cpp
 * @brief A board whose slow readings come from the last take: see `cached_board.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-board/cached_board.hpp"

namespace prvsly::admin {

bool CachedBoard::Due(double now) const { return now >= m_NextTake.load(std::memory_order_acquire); }

void CachedBoard::Take(double now) {
  m_Last.Publish(SlowReadings{
      .arm_megahertz = m_pBoard->ArmMegahertz(),
      .temperature_celsius = m_pBoard->TemperatureCelsius(),
      .throttled = m_pBoard->Throttled(),
      .disk = m_pBoard->Disk(),
  });
  m_NextTake.store(now + m_EverySeconds, std::memory_order_release);
}

CachedBoard::SlowReadings CachedBoard::Last() const { return m_Last.Read().value_or(SlowReadings{}); }

std::optional<std::uint32_t> CachedBoard::ArmMegahertz() const { return Last().arm_megahertz; }

std::optional<double> CachedBoard::TemperatureCelsius() const { return Last().temperature_celsius; }

std::optional<std::uint32_t> CachedBoard::Throttled() const { return Last().throttled; }

std::optional<DiskReading> CachedBoard::Disk() const { return Last().disk; }

}  // namespace prvsly::admin
