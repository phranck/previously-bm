//
// core_call_test.cpp
//
// Tests that a callable passed through a runner runs once, inside the runner,
// and that its result comes back to the caller.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/concurrency/core_call.hpp"
#include "core/testing/check.hpp"

namespace {

using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "core call";

/// What the callable under test returns, distinct from a default `int`.
constexpr int kResult = 41;

/// How many times `CountingRunner()` was called.
unsigned runner_calls = 0;

/// Whether `CountingRunner()` is inside the function it was given, `true` only while that function runs.
bool inside_runner = false;

/**
 * @brief A runner that runs the function at once and counts the call, as a core runs a task it was given.
 * @param function The function to run.
 * @param context What it gets.
 */
void CountingRunner(prvsly::CoreTask::Function function, void *context) {
  ++runner_calls;
  inside_runner = true;
  function(context);
  inside_runner = false;
}

}  // namespace

int main() {
  unsigned calls = 0;
  bool ran_inside = false;
  prvsly::CallThrough(CountingRunner, [&] {
    ++calls;
    ran_inside = inside_runner;
  });
  Check(calls == 1 && runner_calls == 1 && ran_inside, kName, "a call without a result runs once, inside the runner");

  const int result = prvsly::EvaluateThrough<int>(CountingRunner, [&] { return inside_runner ? kResult : 0; });
  Check(result == kResult && runner_calls == 2, kName, "a call with a result runs inside the runner and returns its result");
  return prvsly::test::Finish();
}
