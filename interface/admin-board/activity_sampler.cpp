/**
 * @file activity_sampler.cpp
 * @brief The sampler: see `activity_sampler.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-board/activity_sampler.hpp"

#include "interface/admin-board/busy_share.hpp"

#include <algorithm>

namespace prvsly::admin {

namespace {

/// Per cent of a whole, as a factor to multiply a share by: `kPercentOfAll`.
constexpr double kPercentFactor = static_cast<double>(kPercentOfAll);

}  // namespace

std::optional<CoreShares> ActivitySampler::Cores(const BoardSource &board, double now) {
  CoresSample sample{.at = now};
  sample.count = board.Cores(sample.times);
  const CoresSample before = m_Cores;
  m_Cores = sample;
  if (sample.count == 0 || now - before.at > kComparableSeconds || before.count != sample.count) {
    return std::nullopt;
  }
  CoreShares shares{.count = sample.count};
  for (std::size_t core = 0; core < sample.count; ++core) {
    shares.percent.at(core) = BusyShare(before.times.at(core), sample.times.at(core)) * kPercentFactor;
  }
  return shares;
}

std::optional<EmulatorCost> ActivitySampler::Emulator(const BoardSource &board, double now) {
  const std::optional<EmulatorReading> reading = board.Emulator();
  const EmulatorSample before = m_Emulator;
  if (!reading) {
    m_Emulator = {};
    return std::nullopt;
  }
  m_Emulator = {.valid = true, .at = now, .busy_seconds = reading->busy_seconds};
  EmulatorCost cost{.cpu_percent = std::nullopt, .memory_mb = reading->memory_mb, .uptime_seconds = reading->uptime_seconds};
  const double interval = now - before.at;
  if (before.valid && interval > 0.0 && interval <= kComparableSeconds) {
    cost.cpu_percent = std::max(0.0, reading->busy_seconds - before.busy_seconds) * kPercentFactor / interval;
  }
  return cost;
}

}  // namespace prvsly::admin
