/**
 * @file i860_runner.cpp
 * @brief The NeXTdimension's i860 on a core of its own: see `i860_runner.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/dimension/i860_runner.hpp"

namespace prvsly::dimension {

bool I860Runner::Start() {
  m_bStop.store(false);
  if (!m_pCore->Start(&RunOnCore, this)) {
    return false;
  }
  m_bStarted = true;
  return true;
}

void I860Runner::Stop() {
  if (!m_bStarted) {
    return;
  }
  m_bStop.store(true);
  m_pCore->Wake();
  m_pCore->Join();
  m_bStarted = false;
}

void I860Runner::Pause(bool paused) {
  if (!paused) {
    m_State.store(State::Run);
    if (m_bStarted) {
      m_pCore->Wake();
    }
    return;
  }
  if (!m_bStarted) {
    m_State.store(State::Parked);
    return;
  }
  // A pause already wanted or answered stays as it is.
  State running = State::Run;
  m_State.compare_exchange_strong(running, State::PauseWanted);
  m_pCore->Wake();
  // The loop stores `Parked` itself, after its last cycle, so nothing of the
  // board changes once this has read it.
  while (m_State.load() != State::Parked) {
  }
}

void I860Runner::BudgetArrived() {
  if (m_bWaiting.load() && std::atomic_ref<int>{*m_pBudget}.load() > 0) {
    m_pCore->Wake();
  }
}

void I860Runner::RunOnCore(void *context) { static_cast<I860Runner *>(context)->Run(); }

void I860Runner::Run() {
  const std::atomic_ref<int> budget{*m_pBudget};
  while (!m_bStop.load()) {
    State state = m_State.load();
    if (state == State::PauseWanted) {
      // The answer. It fails only if the emulator's thread stored `Run` meanwhile, and the next round then runs.
      m_State.compare_exchange_strong(state, State::Parked);
      continue;
    }
    if (state == State::Parked) {
      m_pCore->Wait();
      continue;
    }
    m_pBoard->TakeMessages();
    if (m_pBoard->Halted()) {
      // A halted i860 uses its time up without running, and looks at its messages again at the next refill.
      budget.store(0);
    }
    if (budget.load() <= 0) {
      m_bWaiting.store(true);
      // Tested again now that the flag is set: a refill that came before the flag sent no wake.
      if (budget.load() <= 0 && !m_bStop.load() && m_State.load() == State::Run) {
        m_pCore->Wait();
      }
      m_bWaiting.store(false);
      continue;
    }
    for (int cycle = 0; cycle < kRunnerBatchCycles; ++cycle) {
      m_pBoard->RunCycle();
    }
    budget.fetch_sub(kRunnerBatchCycles);
  }
}

}  // namespace prvsly::dimension
