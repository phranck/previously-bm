/**
 * @file send_pace_test.cpp
 * @brief Tests how many bytes the server hands a socket in one call (`send_pace.hpp`): few calls to a fast client, and calls a slow client takes well within the write deadline.
 *
 * Each test sends an endless body for a while, a wire a step at most as the
 * server does, to a socket that queues as Circle's does on a Pi: it takes a
 * call whole while fewer than `kSocketQueueBytes` wait, and none otherwise,
 * and its client acknowledges at a steady rate.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-frame/send_pace.hpp"

#include <algorithm>
#include <cstddef>

namespace {

using prvsly::admin::kSendPaceSeconds;
using prvsly::admin::kSocketQueueBytes;
using prvsly::admin::kWireBytesMax;
using prvsly::admin::kWriteSeconds;
using prvsly::admin::SendPace;
using prvsly::test::Check;

/// The suite's name in every check.
constexpr const char *kName = "send_pace";
/// The time the first step comes at, in seconds: `100`.
constexpr double kStart = 100.0;
/// The seconds between two steps of a Pi's admin while it sends: `0.01`, the turn of the other tasks that one yield costs there.
constexpr double kSendingStep = 0.01;
/// The seconds each run sends for: `60`.
constexpr double kRunSeconds = 60.0;
/// The bytes a second the slowest client takes: `5000`, the least a Pi's Wi-Fi carried to the wifi check.
constexpr double kWifiBytesPerSecond = 5000.0;
/// The bytes a second a client on a Pi's Ethernet takes: `12500000`, 100 Mbit/s.
constexpr double kEthernetBytesPerSecond = 12.5e6;
/// The calls a run may take beyond one a wire, before the pace knows the client's rate: `4`.
constexpr std::size_t kRampCallsMax = 4;
/// The seconds a client is not sent anything between two answers: `100`.
constexpr double kRestSeconds = 100.0;

/** @brief What the socket of a run took. */
struct Run {
  std::size_t calls = 0;      ///< The calls it took; `0` by default.
  std::size_t bytes = 0;      ///< The bytes it took; `0` by default.
  double longest_wait = 0.0;  ///< The most seconds between two calls it took; `0` by default.
};

/**
 * @brief Sends for `kRunSeconds` to a socket that queues as Circle's does, a wire a step at most.
 * @param pace The pace that sizes the calls.
 * @param bytes_per_second The bytes the client acknowledges each second.
 * @param start The time of the first step, in seconds.
 * @return What the socket took.
 */
Run SendFor(SendPace &pace, double bytes_per_second, double start) {
  Run run;
  double queued = 0.0;
  double last_call = start;
  for (double now = start; now < start + kRunSeconds; now += kSendingStep) {
    pace.Step(now);
    std::size_t left = kWireBytesMax;
    while (left > 0 && queued < static_cast<double>(kSocketQueueBytes)) {
      const std::size_t piece = pace.Piece(left);
      queued += static_cast<double>(piece);
      left -= piece;
      pace.Taken(piece);
      ++run.calls;
      run.bytes += piece;
      run.longest_wait = std::max(run.longest_wait, now - last_call);
      last_call = now;
    }
    queued = std::max(0.0, queued - (bytes_per_second * kSendingStep));
  }
  return run;
}

/** @brief A client on Ethernet takes a body in about one call a wire, since every call costs a turn of the Pi's other tasks. */
void TestAFastClientTakesAWireACall() {
  SendPace pace;
  const Run run = SendFor(pace, kEthernetBytesPerSecond, kStart);
  Check(run.calls <= (run.bytes / kWireBytesMax) + kRampCallsMax, kName, "a client that takes everything at once is sent a whole wire a call, after the first few");
}

/** @brief A client on a slow Wi-Fi gets calls it takes within a tenth of the write deadline, so the deadline ends only a client that stops. */
void TestASlowClientTakesEveryCallSoon() {
  SendPace pace;
  const Run run = SendFor(pace, kWifiBytesPerSecond, kStart);
  Check(run.longest_wait <= 2 * kSendPaceSeconds, kName, "a client that takes a few kilobytes a second lets the next call in within about kSendPaceSeconds");
  Check(run.longest_wait < kWriteSeconds && run.bytes > kSocketQueueBytes, kName, "and so takes the body on without reaching the write deadline");
}

/** @brief The time between two answers, when nothing waits, does not lower the client's rate. */
void TestARestKeepsThePace() {
  SendPace pace;
  const Run first = SendFor(pace, kEthernetBytesPerSecond, kStart);
  pace.Rest();
  const Run second = SendFor(pace, kEthernetBytesPerSecond, kStart + kRunSeconds + kRestSeconds);
  Check(first.bytes > 0 && second.calls <= second.bytes / kWireBytesMax + 1, kName, "after a rest, a fast client is sent whole wires at once");
}

}  // namespace

/**
 * @brief Runs every test of the pace.
 * @return The check framework's result.
 */
int main() {
  TestAFastClientTakesAWireACall();
  TestASlowClientTakesEveryCallSoon();
  TestARestKeepsThePace();
  return prvsly::test::Finish();
}
