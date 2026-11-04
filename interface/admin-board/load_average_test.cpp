/**
 * @file load_average_test.cpp
 * @brief Tests the load average (`load_average.hpp`): when it samples, what a busy core adds, how the three figures rise and fall, and a board that cannot tell its cores.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-board/fixed_board.hpp"
#include "interface/admin-board/load_average.hpp"

#include <array>
#include <cmath>
#include <cstddef>

namespace {

using prvsly::admin::CoreTime;
using prvsly::admin::FixedBoard;
using prvsly::admin::kCoresMax;
using prvsly::admin::kLoadFifteenMinutesSeconds;
using prvsly::admin::kLoadFiveMinutesSeconds;
using prvsly::admin::kLoadOneMinuteSeconds;
using prvsly::admin::kLoadSampleSeconds;
using prvsly::admin::LoadAverage;
using prvsly::test::Check;

constexpr const char *kName = "load average";
constexpr double kStart = 1000.0;
constexpr double kTolerance = 1e-9;
constexpr double kMinute = 60.0;
constexpr double kHour = 3600.0;
/// How many hours the cores run until even the fifteen-minute figure has settled: it keeps `exp(-48)` of the start.
constexpr double kSettlingHours = 12.0;
/// How long the cores run until every figure has settled, in seconds.
constexpr double kSettlingSeconds = kSettlingHours * kHour;
/// How near a settled figure is to the load that was fed in.
constexpr double kSettledTolerance = 1e-6;

/** @brief Four cores whose times a test moves on. */
class Cores {
public:
  /**
   * @brief Moves every core on and tells the board.
   * @param board The board to set.
   * @param seconds How long the cores ran.
   * @param shares How busy each was in that time, from `0` to `1`; the first `count` are used.
   * @param count How many cores there are.
   */
  void Run(FixedBoard &board, double seconds, double shares, std::size_t count) {
    for (std::size_t core = 0; core < count; ++core) {
      m_Times.at(core).busy_seconds += seconds * shares;
      m_Times.at(core).total_seconds += seconds;
    }
    board.SetCores(std::span<const CoreTime>(m_Times).first(count));
  }

private:
  std::array<CoreTime, kCoresMax> m_Times{};  ///< The cores' times so far; all `0` at the start.
};

/** @brief Whether two numbers are the same to within rounding. @param left One. @param right The other. @return `true` if they are. */
bool Near(double left, double right) { return std::fabs(left - right) < kTolerance; }

/** @brief Feeds the load every five seconds while the cores run. @param load The load. @param board The board. @param cores The cores. @param span How long, in seconds. @param shares How busy. @param count How many cores. @param now The clock, which moves on. */
void Feed(LoadAverage &load, FixedBoard &board, Cores &cores, double span, double shares, std::size_t count, double &now) {
  for (double passed = 0.0; passed < span; passed += kLoadSampleSeconds) {
    now += kLoadSampleSeconds;
    cores.Run(board, kLoadSampleSeconds, shares, count);
    load.Update(now, board);
  }
}

void TestThereIsNoLoadUntilTheCoresAreRead() {
  LoadAverage load;
  FixedBoard board;
  load.Update(kStart, board);
  Check(!load.Reading(), kName, "a board that cannot tell its cores has no load");
  Cores cores;
  cores.Run(board, 1.0, 0.0, 4);
  load.Update(kStart + kLoadSampleSeconds, board);
  Check(load.Reading() && load.Reading()->cores == 4 && Near(load.Reading()->one, 0.0), kName, "it starts at zero when the cores are first read, as Linux's does at boot");
}

void TestItSamplesEveryFiveSeconds() {
  LoadAverage load;
  FixedBoard board;
  Cores cores;
  double now = kStart;
  cores.Run(board, 1.0, 0.0, 4);
  load.Update(now, board);
  cores.Run(board, kLoadSampleSeconds, 1.0, 4);
  load.Update(now + kLoadSampleSeconds - 1.0, board);
  Check(Near(load.Reading()->one, 0.0), kName, "a call before the sample is due changes nothing");
  load.Update(now + kLoadSampleSeconds, board);
  Check(load.Reading()->one > 0.0, kName, "the call at the sample's time takes it");
}

void TestACoreBusyForAMinuteReadsTheOneMinuteFigureOfIt() {
  LoadAverage load;
  FixedBoard board;
  Cores cores;
  double now = kStart;
  cores.Run(board, 1.0, 0.0, 1);
  load.Update(now, board);
  Feed(load, board, cores, kMinute, 1.0, 1, now);
  const auto reading = load.Reading();
  Check(Near(reading->one, 1.0 - std::exp(-kMinute / kLoadOneMinuteSeconds)), kName, "one core busy for a minute is 63 per cent of one on the one-minute figure");
  Check(Near(reading->five, 1.0 - std::exp(-kMinute / kLoadFiveMinutesSeconds)), kName, "and less on the five-minute figure");
  Check(Near(reading->fifteen, 1.0 - std::exp(-kMinute / kLoadFifteenMinutesSeconds)), kName, "and less still on the fifteen-minute one");
  Check(reading->cores == 1, kName, "the count of cores travels with the figures");
}

void TestTheFiguresReachTheCoresWorthOfWork() {
  LoadAverage load;
  FixedBoard board;
  Cores cores;
  double now = kStart;
  cores.Run(board, 1.0, 0.0, 4);
  load.Update(now, board);
  Feed(load, board, cores, kSettlingSeconds, 0.5, 4, now);
  Check(std::fabs(load.Reading()->one - 2.0) < kSettledTolerance && std::fabs(load.Reading()->five - 2.0) < kSettledTolerance &&
            std::fabs(load.Reading()->fifteen - 2.0) < kSettledTolerance,
        kName, "four cores half busy for long enough read 2.0 on every figure");
  Feed(load, board, cores, kHour, 1.0, 4, now);
  Check(std::fabs(load.Reading()->one - 4.0) < 1e-6, kName, "four cores flat out read 4.0");
}

void TestAnIdleBoardLetsTheLoadFall() {
  LoadAverage load;
  FixedBoard board;
  Cores cores;
  double now = kStart;
  cores.Run(board, 1.0, 0.0, 2);
  load.Update(now, board);
  Feed(load, board, cores, kHour, 1.0, 2, now);
  const double busy = load.Reading()->one;
  Feed(load, board, cores, kMinute, 0.0, 2, now);
  Check(Near(load.Reading()->one, busy * std::exp(-kMinute / kLoadOneMinuteSeconds)), kName, "a minute of rest takes the one-minute figure down by a factor of e");
}

void TestALongGapIsOneSampleOverTheWholeGap() {
  LoadAverage load;
  FixedBoard board;
  Cores cores;
  double now = kStart;
  cores.Run(board, 1.0, 0.0, 1);
  load.Update(now, board);
  now += kMinute;
  cores.Run(board, kMinute, 1.0, 1);
  load.Update(now, board);
  Check(Near(load.Reading()->one, 1.0 - std::exp(-kMinute / kLoadOneMinuteSeconds)), kName, "a sample that covers a minute weighs a minute, not five seconds");
}

void TestACoreCountThatChangesStartsAgainFromTheNewCount() {
  LoadAverage load;
  FixedBoard board;
  Cores cores;
  double now = kStart;
  cores.Run(board, 1.0, 0.0, 4);
  load.Update(now, board);
  Feed(load, board, cores, kMinute, 1.0, 4, now);
  const double before = load.Reading()->one;
  Cores two;
  two.Run(board, 1.0, 1.0, 2);
  now += kLoadSampleSeconds;
  load.Update(now, board);
  Check(load.Reading()->cores == 2 && Near(load.Reading()->one, before), kName, "the new count is taken and the averages keep what they were");
}

void TestABoardThatLosesItsCoresKeepsTheLoadAndTriesAgain() {
  LoadAverage load;
  FixedBoard board;
  Cores cores;
  double now = kStart;
  cores.Run(board, 1.0, 0.0, 4);
  load.Update(now, board);
  Feed(load, board, cores, kMinute, 1.0, 4, now);
  const double before = load.Reading()->one;
  board.SetCores({});
  now += kLoadSampleSeconds;
  load.Update(now, board);
  Check(Near(load.Reading()->one, before) && load.Reading()->cores == 4, kName, "cores that cannot be read leave the load as it was");
  cores.Run(board, kLoadSampleSeconds, 1.0, 4);
  load.Update(now + kLoadSampleSeconds, board);
  Check(load.Reading()->one > before, kName, "and the next sample is taken from the cores that come back");
}

}  // namespace

int main() {
  TestThereIsNoLoadUntilTheCoresAreRead();
  TestItSamplesEveryFiveSeconds();
  TestACoreBusyForAMinuteReadsTheOneMinuteFigureOfIt();
  TestTheFiguresReachTheCoresWorthOfWork();
  TestAnIdleBoardLetsTheLoadFall();
  TestALongGapIsOneSampleOverTheWholeGap();
  TestACoreCountThatChangesStartsAgainFromTheNewCount();
  TestABoardThatLosesItsCoresKeepsTheLoadAndTriesAgain();
  return prvsly::test::Finish();
}
