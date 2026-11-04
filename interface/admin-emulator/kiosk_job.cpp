/**
 * @file kiosk_job.cpp
 * @brief The one long job about the NeXT at a time: see `kiosk_job.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-emulator/kiosk_job.hpp"

#include "interface/admin-frame/answer.hpp"

namespace prvsly::admin {

namespace {

constexpr std::string_view kKeyDo = "do";        ///< The record's job: `kJobStop`, `kJobRestart` or `kJobPowerOff`.
constexpr std::string_view kKeyState = "state";  ///< How it stands: `kJobRunning`, `kJobDone` or `kJobFailed`.

/**
 * @brief The record's name of a job.
 * @param kind The job.
 * @return `kJobStop`, `kJobRestart` or `kJobPowerOff`.
 */
std::string_view NameOf(KioskJobKind kind) {
  switch (kind) {
    case KioskJobKind::kRestart:
      return kJobRestart;
    case KioskJobKind::kPowerOff:
      return kJobPowerOff;
    case KioskJobKind::kStop:
      break;
  }
  return kJobStop;
}

/**
 * @brief The record's name of how a job stands.
 * @param state How it stands, any but `kNone`, which has no record.
 * @return `kJobRunning`, `kJobDone` or `kJobFailed`.
 */
std::string_view NameOf(KioskJobState state) {
  switch (state) {
    case KioskJobState::kDone:
      return kJobDone;
    case KioskJobState::kFailed:
      return kJobFailed;
    case KioskJobState::kNone:
    case KioskJobState::kRunning:
      break;
  }
  return kJobRunning;
}

}  // namespace

void KioskJob::Begin(KioskJobKind kind, JobRunner *runner) {
  m_Kind = kind;
  m_Outcome = KioskOutcome{};
  m_State = KioskJobState::kRunning;
  if (runner == nullptr || !runner->Begin(*this)) {
    Work();
  }
}

void KioskJob::Work() {
  // The switching off of the Pi is a stop first; the routes ask the Pi only once it finished.
  const KioskOutcome outcome = m_Kind == KioskJobKind::kRestart ? m_pKiosk->Restart() : m_pKiosk->Stop();
  m_Outcome = outcome;
  m_State = outcome.finished ? KioskJobState::kDone : KioskJobState::kFailed;
}

void KioskJob::WriteRecord(json::Writer &out) const {
  if (m_State == KioskJobState::kNone) {
    out.Null();
    return;
  }
  out.BeginObject();
  out.Key(kKeyDo);
  out.String(NameOf(m_Kind));
  out.Key(kKeyState);
  out.String(NameOf(m_State));
  out.Key(kAnswerKeyReason);
  if (m_State == KioskJobState::kRunning) {
    out.Null();
  } else {
    out.String(m_Outcome.reason);
  }
  out.EndObject();
}

}  // namespace prvsly::admin
