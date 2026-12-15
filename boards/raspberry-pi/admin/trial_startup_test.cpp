/**
 * @file trial_startup_test.cpp
 * @brief The trial listener and the guest launch point may be reached in either order.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */
#include "boards/raspberry-pi/admin/trial_startup.hpp"
#include "core/testing/check.hpp"

int main() {
  using prvsly::TrialStartup;
  using prvsly::admin::TrialResult;
  using prvsly::test::Check;
  constexpr auto name = "firmware trial startup";
  TrialStartup ordinary;
  ordinary.Ready(false);
  Check(!ordinary.Waiting(false) && ordinary.Launch() && !ordinary.BeginCheck(), name, "ordinary boot never waits for networking");
  TrialStartup offline;
  offline.Ready(true);
  Check(offline.Waiting(false) && !offline.Waiting(true) && !offline.BeginCheck() && !offline.Launch(), name, "no listener returns to the previous selector");
  offline.Finish(TrialResult::Promoted);
  Check(!offline.Launch(), name, "a late result cannot override a decision to restart");
  for (const auto result : {TrialResult::Ordinary, TrialResult::Reverted, TrialResult::Promoted, TrialResult::Repair}) {
    TrialStartup start;
    Check(start.Starting() && !start.BeginCheck(), name, "early listener cannot promote before kernel startup");
    start.Ready(true);
    Check(!start.Starting() && !start.Launch() && start.Waiting(false), name, "late listener keeps the guest ROM stopped");
    Check(start.BeginCheck() && !start.BeginCheck() && start.Waiting(true), name, "one full check, no reset during selector writes");
    start.Finish(result);
    Check(!start.Waiting(true) && !start.BeginCheck(), name, "final decision cannot be reopened");
    Check(start.Launch() == (result == TrialResult::Promoted || result == TrialResult::Repair), name, "rejected or unrecognized managed trial never enters ROM");
  }
  return prvsly::test::Finish();
}
