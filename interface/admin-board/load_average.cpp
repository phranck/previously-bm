/**
 * @file load_average.cpp
 * @brief The load average: see `load_average.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-board/load_average.hpp"

#include "interface/admin-board/busy_share.hpp"

#include <cmath>

namespace prvsly::admin {

namespace {

/** @brief The cores' busy shares added up over a stretch of time. */
struct Sample {
  double busy = 0.0;      ///< The cores' busy shares added up, from `0` to the count of cores; `0` by default.
  double interval = 0.0;  ///< The seconds the sample covers; `0` by default.
};

/**
 * @brief Moves a load figure towards a sample.
 * @param figure The figure so far.
 * @param sample What the cores did since the last one.
 * @param constant The figure's time constant in seconds: `kLoadOneMinuteSeconds`, `kLoadFiveMinutesSeconds` or `kLoadFifteenMinutesSeconds`.
 * @return The figure after the sample: the old one weighs `exp(-interval / constant)`, so a sample that goes on for the time constant makes up `1 - 1/e` of it.
 */
double Weighted(double figure, const Sample &sample, double constant) {
  const double kept = std::exp(-sample.interval / constant);
  return figure * kept + sample.busy * (1.0 - kept);
}

}  // namespace

void LoadAverage::Update(double now, const BoardSource &board) {
  if (m_bStarted && now < m_NextAt) {
    return;
  }
  m_NextAt = now + kLoadSampleSeconds;
  std::array<CoreTime, kCoresMax> cores{};
  const std::size_t count = board.Cores(cores);
  if (count == 0) {
    return;
  }
  if (m_bStarted && count == m_nCores) {
    Sample sample{.busy = 0.0, .interval = now - m_LastAt};
    for (std::size_t core = 0; core < count; ++core) {
      sample.busy += BusyShare(m_Last.at(core), cores.at(core));
    }
    m_One = Weighted(m_One, sample, kLoadOneMinuteSeconds);
    m_Five = Weighted(m_Five, sample, kLoadFiveMinutesSeconds);
    m_Fifteen = Weighted(m_Fifteen, sample, kLoadFifteenMinutesSeconds);
  }
  m_Last = cores;
  m_nCores = count;
  m_LastAt = now;
  m_bStarted = true;
}

std::optional<LoadReading> LoadAverage::Reading() const {
  if (!m_bStarted) {
    return std::nullopt;
  }
  return LoadReading{.one = m_One, .five = m_Five, .fifteen = m_Fifteen, .cores = m_nCores};
}

}  // namespace prvsly::admin
