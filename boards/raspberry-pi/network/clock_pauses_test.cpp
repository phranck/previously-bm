//
// clock_pauses_test.cpp
//
// Tests of boards/raspberry-pi/network/clock_pauses.hpp: while the clock
// has never been set, a failed attempt is tried again within seconds, with
// a pause that grows up to five minutes; once it has been set, the time is
// set again every fifteen minutes, and a failure waits five minutes.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "boards/raspberry-pi/network/clock_pauses.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstddef>

namespace {

using prvsly::test::Check;

constexpr const char *kName = "clock_pauses";

/// What an attempt of the clock's task met, as its DNS and NTP clients
/// answer: the name did not resolve, the server gave no time, or the time
/// was set.
enum class Attempt {
  kNoServer,  ///< `CDNSClient::Resolve()` failed: `"Cannot find the NTP server"`.
  kNoTime,    ///< `CNTPClient::GetTime()` returned `0`: `"No time from the NTP server"`.
  kSet,       ///< The time was set.
};

/**
 * @brief Whether an attempt set the time, as `SetTimeOnce()` reports it.
 * @param attempt What the attempt met.
 * @return `true` for `Attempt::kSet`, `false` for a failure.
 */
constexpr bool Succeeded(Attempt attempt) { return attempt == Attempt::kSet; }

/// Failures in a row after the start, before the first success: `10`,
/// enough for the pause to reach five minutes and stay there.
constexpr std::size_t kFailuresAtStart = 10;
/// The pauses after those failures, in seconds: from 2, doubled each time,
/// up to 300.
constexpr std::array<unsigned, kFailuresAtStart> kPausesAtStart = {2, 4, 8, 16, 32, 64, 128, 256, 300, 300};
/// The pause after a success, in seconds: 900, fifteen minutes.
constexpr unsigned kPauseAfterSuccess = 900;
/// The pause after a failure once the time was set, in seconds: 300.
constexpr unsigned kPauseAfterLaterFailure = 300;

/**
 * @brief Checks the pauses after failures right after the start, the
 *        first DNS failure and NTP silence alternating.
 */
void CheckFailuresAtStart() {
  prvsly::ClockPauses pauses;
  bool all = true;
  for (std::size_t index = 0; index < kFailuresAtStart; ++index) {
    const Attempt attempt = index % 2 == 0 ? Attempt::kNoServer : Attempt::kNoTime;
    all = all && pauses.After(Succeeded(attempt)) == kPausesAtStart.at(index);
  }
  Check(all, kName, "failures before the first success wait 2 s, doubling up to 300 s");
}

/** @brief Checks the pauses after the first success and the failures after it. */
void CheckAfterFirstSuccess() {
  prvsly::ClockPauses pauses;
  const bool first_retry = pauses.After(Succeeded(Attempt::kNoServer)) == kPausesAtStart.front();
  Check(first_retry, kName, "a DNS failure right after the start is tried again after 2 s");
  Check(pauses.After(Succeeded(Attempt::kSet)) == kPauseAfterSuccess, kName, "a success waits 900 s");
  Check(pauses.After(Succeeded(Attempt::kNoTime)) == kPauseAfterLaterFailure, kName,
        "a failure after the first success waits 300 s");
  Check(pauses.After(Succeeded(Attempt::kNoServer)) == kPauseAfterLaterFailure, kName,
        "a second failure after it waits 300 s as well");
  Check(pauses.After(Succeeded(Attempt::kSet)) == kPauseAfterSuccess, kName, "the next success waits 900 s again");
}

}  // namespace

int main() {
  CheckFailuresAtStart();
  CheckAfterFirstSuccess();
  return prvsly::test::Finish();
}
