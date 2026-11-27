/**
 * @file clock_refresh_test.cpp
 * @brief Tests when a display that refreshes on the clock alone refreshes
 *        next (`clock_refresh.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/picture/clock_refresh.hpp"

#include "core/testing/check.hpp"

#include <cstdint>

namespace {

using prvsly::NextClockRefresh;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "clock refresh";
/// A refresh's period in the tests, in ticks: `1000`.
constexpr std::uint64_t kPeriod = 1000;
/// A refresh's time in the tests, in ticks: `50000`.
constexpr std::uint64_t kLast = 50000;

/** @brief The first wait lasts one period from the moment it starts. */
void TestFirstRefresh() {
  Check(NextClockRefresh(0, 7000, kPeriod) == 8000, kName, "the first refresh is one period after the first wait starts");
}

/** @brief A wait within a period ends at the refresh after the last one. */
void TestWaitWithinThePeriod() {
  Check(NextClockRefresh(kLast, kLast, kPeriod) == kLast + kPeriod, kName,
        "a wait right after a refresh ends one period later");
  Check(NextClockRefresh(kLast, kLast + 999, kPeriod) == kLast + kPeriod, kName,
        "a wait late in the period ends at the next refresh");
}

/** @brief A wait that starts after a refresh was due keeps to the grid. */
void TestMissedRefreshes() {
  Check(NextClockRefresh(kLast, kLast + kPeriod, kPeriod) == kLast + 2 * kPeriod, kName,
        "a wait that starts as a refresh is due ends at the one after it");
  Check(NextClockRefresh(kLast, kLast + 3500, kPeriod) == kLast + 4000, kName,
        "a wait after missed refreshes ends at the next one on the grid");
}

/** @brief A time before the last refresh starts the grid anew. */
void TestTimeBeforeTheLastRefresh() {
  Check(NextClockRefresh(kLast, kLast - 10, kPeriod) == kLast - 10 + kPeriod, kName,
        "a time before the last refresh waits one period from now");
}

}  // namespace

int main() {
  TestFirstRefresh();
  TestWaitWithinThePeriod();
  TestMissedRefreshes();
  TestTimeBeforeTheLastRefresh();
  return prvsly::test::Finish();
}
