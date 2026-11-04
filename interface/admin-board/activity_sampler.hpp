/**
 * @file activity_sampler.hpp
 * @brief What every core is doing and what the emulator costs, as differences between the readings of one asker.
 *
 * **Every figure here is a difference between two moments.** A core's times
 * are totals since the board started, and a total says nothing about now, so a
 * sampler keeps the last readings it took and reports what has changed since,
 * as a load monitor always has. That has three consequences. The first
 * reading has nothing to compare against and says none rather than a figure it
 * cannot have. So does the first after nobody has asked for a while
 * (`kComparableSeconds`), because a difference across an hour is the average of
 * that hour, and a window opened now would show it as what the board does now.
 * And every asker keeps a sampler of its own: an open stream has one, and
 * `GET /api/activity` shares one among all who ask it, so two browsers asking
 * there shorten each other's window. The shares stay right either way, since
 * they are measured against the real time between the two readings.
 *
 * The cores and the emulator are sampled apart, each against its own last
 * reading, because a stream sends them at different rates. Pure, so
 * `activity_sampler_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_BOARD_ACTIVITY_SAMPLER_HPP_
#define PRVSLY_INTERFACE_ADMIN_BOARD_ACTIVITY_SAMPLER_HPP_

#include "interface/admin-board/board_source.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace prvsly::admin {

/// How old a reading may be and still be compared against, in seconds: `5`. A reading older than this was left by a window that has since been closed, and what changed since then is not what the board does now.
inline constexpr double kComparableSeconds = 5.0;

/// How busy each core was.
struct CoreShares {
  std::array<double, kCoresMax> percent{};  ///< Per cent busy per core in the board's order, from `0` to `100`; the first `count` are set.
  std::size_t count = 0;                    ///< How many cores there are, from `1` to `kCoresMax`; `0` by default.
};

/// What the emulator has cost since the last reading.
struct EmulatorCost {
  std::optional<double> cpu_percent;        ///< The per cent of one core it used since the last reading, above `100` while a second thread works; none without an earlier reading to compare against. None by default.
  std::optional<std::uint32_t> memory_mb;   ///< The megabytes it holds, or none where the board cannot tell; none by default.
  std::uint32_t uptime_seconds = 0;         ///< The seconds since it started; `0` by default.
};

/** @brief One asker's last readings. */
class ActivitySampler {
public:
  /**
   * @brief What each core has been doing since the last time this was asked.
   * @param board The board whose cores are read.
   * @param now The time in seconds on a clock that only goes forward.
   * @return The shares, or none where there is nothing to compare against: the first reading, one after more than `kComparableSeconds` of silence, one after the count of cores changed, and one from a board that cannot tell its cores.
   */
  [[nodiscard]] std::optional<CoreShares> Cores(const BoardSource &board, double now);

  /**
   * @brief What the emulator has cost since the last time this was asked.
   * @param board The board whose emulator is read.
   * @param now The time in seconds on a clock that only goes forward.
   * @return The cost, or none while the emulator does not run. Its `cpu_percent` is none until there is an earlier reading of the same emulator to compare against.
   */
  [[nodiscard]] std::optional<EmulatorCost> Emulator(const BoardSource &board, double now);

private:
  /** @brief The cores as they were at one reading. */
  struct CoresSample {
    double at = 0.0;                         ///< When, in seconds; `0` at the start.
    std::array<CoreTime, kCoresMax> times{}; ///< The cores' times; all `0` at the start.
    std::size_t count = 0;                   ///< How many of them there are; `0` at the start, which is no reading: a board that tells its cores has one or more.
  };

  /** @brief The emulator as it was at one reading. */
  struct EmulatorSample {
    bool valid = false;           ///< Whether a reading was taken; `false` at the start.
    double at = 0.0;              ///< When, in seconds; `0` at the start.
    double busy_seconds = 0.0;    ///< What it had used of a core then; `0` at the start.
  };

  CoresSample m_Cores;        ///< The last reading of the cores.
  EmulatorSample m_Emulator;  ///< The last reading of the emulator.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_BOARD_ACTIVITY_SAMPLER_HPP_
