/**
 * @file first_start.cpp
 * @brief The first start's fetch: see `first_start.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-disks/first_start.hpp"

#include "interface/admin-disks/system_fetcher.hpp"

namespace prvsly::admin {

void FirstStart::Step(bool network_ready, FetchStarter &starter, double now) {
  if (m_State.phase == FirstStartPhase::kNetwork) {
    if (!network_ready || !starter.StartFetch(*m_pSystem, now)) {
      return;
    }
    m_State = {.phase = FirstStartPhase::kFetching};
  }
  if (m_State.phase != FirstStartPhase::kFetching && m_State.phase != FirstStartPhase::kUnpacking) {
    return;
  }
  const JobRecord *record = starter.FetchRecord();
  if (record == nullptr) {
    return;
  }
  if (record->running) {
    m_State = {.phase = record->doing == kFetchDoingUnpacking ? FirstStartPhase::kUnpacking : FirstStartPhase::kFetching,
               .part_done = record->part_done,
               .part_of = record->part_of};
  } else if (record->ok) {
    m_State = {.phase = FirstStartPhase::kDone};
  } else {
    m_State = {.phase = FirstStartPhase::kFailed, .reason = record->failure.reason};
  }
}

void FirstStart::Retry() {
  if (m_State.phase == FirstStartPhase::kFailed) {
    m_State = {.phase = FirstStartPhase::kNetwork};
  }
}

}  // namespace prvsly::admin
