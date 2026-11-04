/**
 * @file activity_sampler_test.cpp
 * @brief Tests what every core is doing and what the emulator costs (`activity_sampler.hpp`): a share is a difference, and the first reading, an old one and a changed board have none.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-board/activity_sampler.hpp"
#include "interface/admin-board/busy_share.hpp"
#include "interface/admin-board/fixed_board.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <span>

namespace {

using prvsly::admin::ActivitySampler;
using prvsly::admin::BusyShare;
using prvsly::admin::CoreTime;
using prvsly::admin::EmulatorReading;
using prvsly::admin::FixedBoard;
using prvsly::admin::kComparableSeconds;
using prvsly::test::Check;

constexpr const char *kName = "activity sampler";
constexpr double kStart = 5000.0;
constexpr double kTolerance = 1e-9;

/** @brief Whether two numbers are the same to within rounding. @param left One. @param right The other. @return `true` if they are. */
bool Near(double left, double right) { return std::fabs(left - right) < kTolerance; }

/** @brief Sets the board's cores to the times of this reading. @param board The board. @param times One per core: busy then total seconds. */
void SetCores(FixedBoard &board, std::span<const CoreTime> times) { board.SetCores(times); }

void TestTheFirstReadingHasNothingToCompareAgainst() {
  FixedBoard board;
  ActivitySampler sampler;
  const std::array<CoreTime, 2> cores{{{.busy_seconds = 100, .total_seconds = 1000}, {.busy_seconds = 200, .total_seconds = 1000}}};
  SetCores(board, cores);
  Check(!sampler.Cores(board, kStart), kName, "a counter is a total since the board started, so one reading says nothing about now");
}

void TestNothingIsComparedAgainstAClockThatHasJustStarted() {
  FixedBoard board;
  ActivitySampler sampler;
  const std::array<CoreTime, 1> cores{{{.busy_seconds = 1, .total_seconds = 2}}};
  SetCores(board, cores);
  Check(!sampler.Cores(board, 1.0), kName, "the first reading is no share even when the clock itself has run for a second only");
  board.SetEmulator(EmulatorReading{.busy_seconds = 1.0, .uptime_seconds = 1, .memory_mb = std::nullopt});
  const auto emulator = sampler.Emulator(board, 1.0);
  Check(emulator && !emulator->cpu_percent, kName, "and so is the emulator's");
}

void TestABoardThatCannotTellItsCoresHasNoSharesAtAll() {
  FixedBoard board;
  ActivitySampler sampler;
  Check(!sampler.Cores(board, kStart) && !sampler.Cores(board, kStart + 1.0), kName, "a board without cores has none at the first reading and none at the next");
}

void TestACoreBusyHalfTheTimeReadsFifty() {
  FixedBoard board;
  ActivitySampler sampler;
  const std::array<CoreTime, 1> first{{{.busy_seconds = 100, .total_seconds = 1000}}};
  const std::array<CoreTime, 1> second{{{.busy_seconds = 150, .total_seconds = 1100}}};
  SetCores(board, first);
  (void)sampler.Cores(board, kStart);
  SetCores(board, second);
  const auto shares = sampler.Cores(board, kStart + 1.0);
  Check(shares && shares->count == 1 && Near(shares->percent.at(0), 50.0), kName, "fifty of the hundred seconds since the last reading is fifty per cent");
}

void TestEveryCoreIsMeasuredOnItsOwn() {
  FixedBoard board;
  ActivitySampler sampler;
  const std::array<CoreTime, 4> first{{{0, 1000}, {0, 1000}, {0, 1000}, {0, 1000}}};
  const std::array<CoreTime, 4> second{{{100, 1100}, {0, 1100}, {50, 1100}, {100, 1200}}};
  SetCores(board, first);
  (void)sampler.Cores(board, kStart);
  SetCores(board, second);
  const auto shares = sampler.Cores(board, kStart + 1.0);
  Check(shares && shares->count == 4 && Near(shares->percent.at(0), 100.0) && Near(shares->percent.at(1), 0.0) && Near(shares->percent.at(2), 50.0) &&
            Near(shares->percent.at(3), 100.0 * 100 / 200),
        kName, "one core pinned and the others not is a different board from one at a quarter everywhere");
}

void TestTwoReadingsAtTheSameMomentAreNotADivisionByZero() {
  FixedBoard board;
  ActivitySampler sampler;
  const std::array<CoreTime, 1> times{{{.busy_seconds = 100, .total_seconds = 1000}}};
  SetCores(board, times);
  (void)sampler.Cores(board, kStart);
  const auto shares = sampler.Cores(board, kStart + 1.0);
  Check(shares && Near(shares->percent.at(0), 0.0), kName, "nothing has happened, which is zero and not a failure");
}

void TestAReadingLeftLongAgoIsNotComparedAgainst() {
  FixedBoard board;
  ActivitySampler sampler;
  const std::array<CoreTime, 1> first{{{.busy_seconds = 100, .total_seconds = 1000}}};
  const std::array<CoreTime, 1> second{{{.busy_seconds = 150, .total_seconds = 1100}}};
  const std::array<CoreTime, 1> third{{{.busy_seconds = 200, .total_seconds = 1200}}};
  SetCores(board, first);
  (void)sampler.Cores(board, kStart);
  SetCores(board, second);
  Check(!sampler.Cores(board, kStart + kComparableSeconds + 1.0), kName, "after the window was closed for a while, the difference would be the average of that while");
  SetCores(board, third);
  const auto again = sampler.Cores(board, kStart + kComparableSeconds + 2.0);
  Check(again && Near(again->percent.at(0), 50.0), kName, "and the reading after that compares against the one that was just taken");
  SetCores(board, third);
  Check(sampler.Cores(board, kStart + kComparableSeconds + 2.0 + kComparableSeconds) .has_value(), kName, "a gap of exactly the window is still compared");
}

void TestEveryAskerMeasuresAgainstItsOwnLastReading() {
  FixedBoard board;
  ActivitySampler first;
  ActivitySampler second;
  const std::array<CoreTime, 1> one{{{.busy_seconds = 100, .total_seconds = 900}}};
  const std::array<CoreTime, 1> two{{{.busy_seconds = 200, .total_seconds = 900}}};
  const std::array<CoreTime, 1> three{{{.busy_seconds = 200, .total_seconds = 1000}}};
  SetCores(board, one);
  (void)first.Cores(board, kStart);
  SetCores(board, two);
  (void)second.Cores(board, kStart + 1.0);
  SetCores(board, three);
  Check(Near(first.Cores(board, kStart + 2.0)->percent.at(0), 100.0) && Near(second.Cores(board, kStart + 2.0)->percent.at(0), 0.0), kName,
        "two windows open at once each compare against their own last reading");
}

void TestACountThatChangesOrAnEmptyBoardHasNoShares() {
  FixedBoard board;
  ActivitySampler sampler;
  const std::array<CoreTime, 2> two{{{.busy_seconds = 100, .total_seconds = 900}, {.busy_seconds = 100, .total_seconds = 900}}};
  const std::array<CoreTime, 1> one{{{.busy_seconds = 150, .total_seconds = 950}}};
  SetCores(board, two);
  (void)sampler.Cores(board, kStart);
  SetCores(board, one);
  Check(!sampler.Cores(board, kStart + 1.0), kName, "a board whose count of cores changed has no shares to compare");
  board.SetCores({});
  Check(!sampler.Cores(board, kStart + 2.0), kName, "a board that cannot tell its cores has none");
  SetCores(board, one);
  Check(!sampler.Cores(board, kStart + 3.0), kName, "and the reading after that has nothing to compare against");
}

void TestAShareBeyondItsRangeIsHeldToIt() {
  CoreTime before{.busy_seconds = 0, .total_seconds = 10};
  Check(Near(BusyShare(before, {.busy_seconds = 20, .total_seconds = 20}), 1.0), kName, "two clocks read a moment apart cannot make a core busier than all the time");
  Check(Near(BusyShare(before, {.busy_seconds = -5, .total_seconds = 20}), 0.0), kName, "or less than none of it");
  Check(Near(BusyShare(before, {.busy_seconds = 5, .total_seconds = 10}), 0.0) && Near(BusyShare(before, {.busy_seconds = 5, .total_seconds = 5}), 0.0), kName,
        "a core whose time stood still or went back was busy for none of it");
}

void TestTheEmulatorCostsWhatItUsedSinceTheLastReading() {
  FixedBoard board;
  ActivitySampler sampler;
  Check(!sampler.Emulator(board, kStart), kName, "no emulator is none");
  board.SetEmulator(EmulatorReading{.busy_seconds = 10.0, .uptime_seconds = 20, .memory_mb = 314});
  const auto first = sampler.Emulator(board, kStart + 1.0);
  Check(first && !first->cpu_percent && first->uptime_seconds == 20 && first->memory_mb == 314, kName, "the first reading has no share yet, but says its uptime and memory");
  board.SetEmulator(EmulatorReading{.busy_seconds = 11.5, .uptime_seconds = 21, .memory_mb = std::nullopt});
  const auto second = sampler.Emulator(board, kStart + 2.0);
  Check(second && second->cpu_percent && Near(*second->cpu_percent, 150.0) && !second->memory_mb, kName,
        "a second thread takes the share above a hundred of one core, and a memory the board cannot tell is none");
}

void TestTheEmulatorShareNeedsAnEarlierReadingOfTheSameEmulator() {
  FixedBoard board;
  ActivitySampler sampler;
  board.SetEmulator(EmulatorReading{.busy_seconds = 10.0, .uptime_seconds = 20, .memory_mb = std::nullopt});
  (void)sampler.Emulator(board, kStart);
  board.SetEmulator(EmulatorReading{.busy_seconds = 11.0, .uptime_seconds = 21, .memory_mb = std::nullopt});
  Check(!sampler.Emulator(board, kStart + kComparableSeconds + 1.0)->cpu_percent, kName, "a reading left long ago is not compared against");
  Check(Near(*sampler.Emulator(board, kStart + kComparableSeconds + 2.0)->cpu_percent, 0.0), kName, "and the one after it is");
  board.SetEmulator(std::nullopt);
  (void)sampler.Emulator(board, kStart + kComparableSeconds + 3.0);
  board.SetEmulator(EmulatorReading{.busy_seconds = 1.0, .uptime_seconds = 1, .memory_mb = std::nullopt});
  Check(!sampler.Emulator(board, kStart + kComparableSeconds + 4.0)->cpu_percent, kName, "an emulator that stopped and started again is a new one with nothing to compare");
  board.SetEmulator(EmulatorReading{.busy_seconds = 0.5, .uptime_seconds = 2, .memory_mb = std::nullopt});
  Check(Near(*sampler.Emulator(board, kStart + kComparableSeconds + 5.0)->cpu_percent, 0.0), kName, "a busy time that went back is no negative share");
  Check(!sampler.Emulator(board, kStart + kComparableSeconds + 5.0)->cpu_percent, kName, "two readings at the same moment have no share and are no division by zero");
}

}  // namespace

int main() {
  TestTheFirstReadingHasNothingToCompareAgainst();
  TestNothingIsComparedAgainstAClockThatHasJustStarted();
  TestABoardThatCannotTellItsCoresHasNoSharesAtAll();
  TestACoreBusyHalfTheTimeReadsFifty();
  TestEveryCoreIsMeasuredOnItsOwn();
  TestTwoReadingsAtTheSameMomentAreNotADivisionByZero();
  TestAReadingLeftLongAgoIsNotComparedAgainst();
  TestEveryAskerMeasuresAgainstItsOwnLastReading();
  TestACountThatChangesOrAnEmptyBoardHasNoShares();
  TestAShareBeyondItsRangeIsHeldToIt();
  TestTheEmulatorCostsWhatItUsedSinceTheLastReading();
  TestTheEmulatorShareNeedsAnEarlierReadingOfTheSameEmulator();
  return prvsly::test::Finish();
}
