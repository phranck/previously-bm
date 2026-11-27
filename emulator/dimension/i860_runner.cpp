/**
 * @file i860_runner.cpp
 * @brief The NeXTdimension's i860 on a core of its own: see `i860_runner.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/dimension/i860_runner.hpp"

#include <algorithm>

namespace prvsly::dimension {

bool I860Runner::Start() {
  m_bStop.store(false);
  m_Budget.store(0);
  m_Rest.Forget();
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

void I860Runner::Grant(int cycles) {
  if (!m_bStarted) {
    return;
  }
  if (m_Rest.Resting()) {
    // The cycles count as rested. The loop's core is woken only for a message or at the end of the rest's span, so
    // a grant to a resting loop is a few loads and stores on this thread.
    const bool span_passed = m_Rest.Pass(cycles);
    if (span_passed || m_pBoard->MessageWaits()) {
      m_Rest.End();
      m_pCore->Wake();
    }
    return;
  }
  m_Budget.fetch_add(cycles);
  if (m_bWaiting.load() && m_Budget.load() > 0) {
    m_pCore->Wake();
  }
  if (m_Budget.load() > m_MostAhead) {
    WaitForLoop();
  }
}

void I860Runner::WaitForLoop() {
  // The emulator's thread keeps step here. The loop counts the cycles down while it runs, sets them to zero for a
  // halted i860, and takes them over where it begins to rest, and each time looks at the flag, so this ends unless the
  // loop is parked, which the same thread asked for. The flag comes before the test: a change of the loop's after the
  // flag finds it and wakes this thread, and one before it shows in the test, so no wake is lost.
  for (;;) {
    m_bGrantWaits.store(true);
    if (!GrantBehind()) {
      break;
    }
    m_pCore->EmulatorWait();
  }
  m_bGrantWaits.store(false);
}

bool I860Runner::GrantBehind() const { return m_Budget.load() > m_MostAhead && m_State.load() == State::Run && !m_Rest.Resting(); }

void I860Runner::AnswerGrant() {
  // Looked at before it is cleared, so a batch while no grant waits writes nothing that both threads share.
  if (m_bGrantWaits.load() && !GrantBehind() && m_bGrantWaits.exchange(false)) {
    m_pCore->EmulatorWake();
  }
}

void I860Runner::RunHere(int cycles) {
  const bool message_waited = TakeWaitingMessages();
  if (m_Rest.Resting()) {
    const bool span_passed = m_Rest.Pass(cycles);
    if (span_passed || message_waited) {
      m_Rest.End();
    }
    return;
  }
  if (m_pBoard->Halted()) {
    return;
  }
  int left = cycles;
  while (left > 0) {
    const int batch = std::min(left, kRunnerBatchCycles);
    m_pBoard->RunCycles(batch);
    left -= batch;
    if (RestsNow()) {
      m_Rest.Begin(left);
      return;
    }
  }
}

void I860Runner::RunOnCore(void *context) { static_cast<I860Runner *>(context)->Run(); }

void I860Runner::Run() {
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
    static_cast<void>(TakeWaitingMessages());
    // A halted i860 uses its cycles up without running, and looks at its messages again at the next grant. The
    // round ends here even where a grant came after the cycles were used up: the next round uses that one up too.
    const bool halted = m_pBoard->Halted();
    if (halted) {
      m_Budget.store(0);
      AnswerGrant();
    }
    const int budget = halted ? 0 : m_Budget.load();
    if (budget <= 0) {
      m_bWaiting.store(true);
      // Tested again now that the flag is set: a grant that came before the flag sent no wake.
      if (m_Budget.load() <= 0 && !m_bStop.load() && m_State.load() == State::Run) {
        m_pCore->Wait();
      }
      m_bWaiting.store(false);
      continue;
    }
    if (RunRound(budget)) {
      RestOnCore();
    }
  }
}

bool I860Runner::TakeWaitingMessages() {
  // `MessageWaits()` never says `false` while one waits, so a round that finds none has nothing to take, and the board
  // is spared the exchange of its port that taking costs.
  if (!m_pBoard->MessageWaits()) {
    return false;
  }
  m_pBoard->TakeMessages();
  return true;
}

bool I860Runner::RunRound(int budget) {
  // Whole batches, as many as the budget asks for and one at least, up to a round's. Each batch ends with the
  // question whether the i860 only waits, which finds its loop at the batches' ends (`kRestHistory`). Only the budget
  // and a grant that waits are settled once for the round. The board runs a batch after one with an effect at once,
  // and the rest notes those batches as `RestsNow()` would have, so only the last of each call is asked about.
  const int batches = std::clamp((budget + kRunnerBatchCycles - 1) / kRunnerBatchCycles, 1, kRunnerRoundBatches);
  int left = batches;
  int ran = 0;
  bool rests = false;
  while (left > 0 && !rests) {
    const Board::BatchRun run = m_pBoard->RunBatches(left);
    ran += run.batches * kRunnerBatchCycles;
    left -= run.batches;
    if (run.batches > 1) {
      m_Rest.Effected(run.last_start_effects);
    }
    rests = RestsNow();
  }
  m_Budget.fetch_sub(ran);
  AnswerGrant();
  return rests;
}

bool I860Runner::RestsNow() {
  return m_Rest.OnlyWaits(m_pBoard->Effects(), [this] { return m_pBoard->Fingerprint(); }) && !m_pBoard->MessageWaits();
}

void I860Runner::RestOnCore() {
  // The rest takes what was granted and not run, as a resting i860 owes nothing. Cycles the loop ran beyond its
  // grants, which a whole batch may, stay owed.
  const int owed = m_Budget.exchange(0);
  if (owed < 0) {
    m_Budget.fetch_add(owed);
  }
  m_Rest.Begin(std::max(owed, 0));
  AnswerGrant();
  // Tested with the rest begun, each time before the wait. Whoever ends the rest, a grant, a pause or a stop,
  // changes what is tested first and wakes the core after, so the wake either finds the loop waiting or stays for
  // its next wait (`Core::Wait()`), and none is lost.
  while (m_Rest.Resting() && !m_bStop.load() && m_State.load() == State::Run) {
    m_pCore->Wait();
  }
  // A grant has ended the rest already; a pause or a stop ends it here.
  m_Rest.End();
}

}  // namespace prvsly::dimension
