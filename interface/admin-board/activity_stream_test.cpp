/**
 * @file activity_stream_test.cpp
 * @brief Tests the stream Activity Monitor listens to (`activity_stream.hpp`): which event comes when, at what pace, and what happens when the browser goes.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-board/activity_stream.hpp"
#include "interface/admin-board/fixed_board.hpp"
#include "interface/admin-frame/fixed_platform.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::ActivityStream;
using prvsly::admin::CoreTime;
using prvsly::admin::FixedBoard;
using prvsly::admin::FixedPlatform;
using prvsly::admin::kCoresEverySeconds;
using prvsly::admin::kEventBytesMax;
using prvsly::admin::kRestEverySeconds;
using prvsly::admin::kStreamsPerSource;
using prvsly::admin::LoadAverage;
using prvsly::admin::StreamCount;
using prvsly::admin::StreamSources;
using prvsly::test::Check;

constexpr const char *kName = "activity stream";
constexpr double kStart = 1000.0;
constexpr prvsly::admin::SourceAddress kSource = 0x0a000007;
constexpr std::string_view kRestStart = "event: rest\ndata: {\"model\":\"Test Machine\",\"board\":\"pi5\"";
constexpr std::string_view kCoresFirst = "event: cores\ndata: {\"cores\":null}\n\n";
constexpr std::string_view kEventEnd = "}\n\n";
/// How long after the first browser the next one comes, in seconds: `0.1`, before the first one's next `rest` would have been due.
constexpr double kReopenAfter = 0.1;
/// The seconds between two calls of the walk that checks the pace: `0.15`, which divides neither interval, so a call is always a little late for the event.
constexpr double kWalkStep = 0.15;
/// How long the walk goes on, in steps: `199`, which ends at `29.85` seconds.
constexpr int kWalkSteps = 199;
/// The `rest` events the walk sees: one at the start and one every half second until `29.5`.
constexpr int kRestEventsInWalk = 60;

/** @brief A stream with everything behind it. */
struct Rig {
  FixedPlatform platform;                  ///< The machine.
  FixedBoard board;                        ///< The board.
  LoadAverage load;                        ///< The load, never updated here.
  StreamCount count;                       ///< The streams that are open.
  ActivityStream stream;                   ///< The stream under test.
  StreamSources sources{.platform = &platform, .board = &board, .load = &load, .count = &count, .source = kSource};  ///< What the stream reads from.

  /** @brief Opens the stream the way the routes do: its place is counted first. @param now The time. */
  void Open(double now) {
    (void)count.Take(kSource);
    stream.Open(sources, now);
  }

  /** @brief Asks the stream for an event. @param now The time. @return The event's bytes; empty if none is due. */
  std::string Next(double now) {
    std::array<char, kEventBytesMax> out{};
    const std::size_t size = stream.Next(now, out);
    return {out.data(), size};
  }

  /** @brief Sets the one core's times. @param busy_seconds The busy seconds. @param total_seconds The total seconds. */
  void SetCore(double busy_seconds, double total_seconds) {
    const std::array<CoreTime, 1> cores{{{.busy_seconds = busy_seconds, .total_seconds = total_seconds}}};
    board.SetCores(cores);
  }
};

void TestAStreamThatIsNotOpenSendsNothing() {
  Rig rig;
  Check(!rig.stream.InUse() && rig.Next(kStart).empty(), kName, "a stream nobody listens to has no event");
}

void TestTheFirstEventIsTheRestAndThenTheCores() {
  Rig rig;
  rig.SetCore(0, 100);
  rig.Open(kStart);
  const std::string rest = rig.Next(kStart);
  Check(rest.starts_with(kRestStart) && rest.ends_with(kEventEnd), kName, "the first event is `rest`, so the window knows the board before it draws a core");
  Check(rig.Next(kStart) == kCoresFirst, kName, "and the `cores` follows, a gap because a share needs two readings");
  Check(rig.Next(kStart).empty(), kName, "and then nothing is due");
}

void TestTheCoresComeFiveTimesASecond() {
  Rig rig;
  rig.SetCore(0, 100);
  rig.Open(kStart);
  (void)rig.Next(kStart);
  (void)rig.Next(kStart);
  rig.SetCore(50, 200);
  Check(rig.Next(kStart + kCoresEverySeconds - 0.01).empty(), kName, "just before a fifth of a second nothing is due");
  Check(rig.Next(kStart + kCoresEverySeconds) == "event: cores\ndata: {\"cores\":[50.0]}\n\n", kName, "after it the cores are sent, as the share since the last reading");
}

void TestTheRestComesBeforeTheCoresWhereBothAreDue() {
  Rig rig;
  rig.SetCore(0, 100);
  rig.Open(kStart);
  (void)rig.Next(kStart);
  (void)rig.Next(kStart);
  const double later = kStart + kRestEverySeconds;
  Check(rig.Next(later).starts_with(kRestStart), kName, "where both are due the rest is sent first");
  Check(rig.Next(later).starts_with("event: cores"), kName, "and the cores the next time it is asked");
  Check(rig.Next(later).empty(), kName, "and neither is due again at once");
}

void TestAStreamThatFellBehindSendsOneOfEachAndNoBurst() {
  Rig rig;
  rig.SetCore(0, 100);
  rig.Open(kStart);
  (void)rig.Next(kStart);
  (void)rig.Next(kStart);
  const double later = kStart + 100.0;
  Check(rig.Next(later).starts_with(kRestStart) && rig.Next(later).starts_with("event: cores") && rig.Next(later).empty(), kName,
        "a browser that did not read for a long time is sent one of each and not every one it missed");
  Check(rig.Next(later + kCoresEverySeconds - 0.01).empty() && rig.Next(later + kCoresEverySeconds).starts_with("event: cores"), kName, "and the cores go on from there at their pace");
}

void TestTheRestKeepsItsPaceWhereTheServerMovesInSteps() {
  Rig rig;
  rig.Open(kStart);
  int rests = 0;
  for (int step = 0; step <= kWalkSteps; ++step) {
    const double now = kStart + step * kWalkStep;
    for (std::string event = rig.Next(now); !event.empty(); event = rig.Next(now)) {
      rests += event.starts_with("event: rest") ? 1 : 0;
    }
  }
  Check(rests == kRestEventsInWalk, kName, "a stream asked every so often, a little late for each event, still sends two a second");
}

void TestEndingGivesThePlaceBackOnce() {
  Rig rig;
  rig.Open(kStart);
  rig.stream.Ended();
  Check(!rig.stream.InUse() && rig.Next(kStart + 1.0).empty(), kName, "a stream that ended is free and sends nothing");
  rig.stream.Ended();
  std::size_t taken = 0;
  while (rig.count.Take(kSource)) {
    ++taken;
  }
  Check(taken == kStreamsPerSource, kName, "its place went back, once, so the source may open all it is allowed to");
}

void TestAStreamOpenedAgainStartsAgain() {
  Rig rig;
  rig.SetCore(0, 100);
  rig.Open(kStart);
  (void)rig.Next(kStart);
  (void)rig.Next(kStart);
  rig.stream.Ended();
  rig.Open(kStart + kReopenAfter);
  Check(rig.Next(kStart + kReopenAfter).starts_with(kRestStart) && rig.Next(kStart + kReopenAfter) == kCoresFirst, kName,
        "the next browser is sent the rest at once and has no share yet, whatever the one before it saw");
}

}  // namespace

int main() {
  TestAStreamThatIsNotOpenSendsNothing();
  TestTheFirstEventIsTheRestAndThenTheCores();
  TestTheCoresComeFiveTimesASecond();
  TestTheRestComesBeforeTheCoresWhereBothAreDue();
  TestAStreamThatFellBehindSendsOneOfEachAndNoBurst();
  TestTheRestKeepsItsPaceWhereTheServerMovesInSteps();
  TestEndingGivesThePlaceBackOnce();
  TestAStreamOpenedAgainStartsAgain();
  return prvsly::test::Finish();
}
