/**
 * @file copy_job.cpp
 * @brief The one copy of a disk at a time: see `copy_job.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-disks/copy_job.hpp"

#include "interface/admin-disks/card_layout.hpp"
#include "interface/admin-disks/card_name.hpp"
#include "interface/admin-disks/disk_reasons.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <span>

namespace prvsly::admin {

namespace {

constexpr std::string_view kStepCopy = "copy";         ///< The one step of `kJobBackUp`, as the Python helper names it.
constexpr std::string_view kStepPutBack = "put-back";  ///< The one step of `kJobRestore`.
constexpr std::string_view kDoingCopying = "copying";  ///< What either step does while it runs, which the page says in words as `installer.doing.copying`.
constexpr std::int64_t kSteps = 1;                     ///< How many steps either job takes: one.

constexpr std::string_view kKeyDo = "do";                   ///< The record's job.
constexpr std::string_view kKeySystem = "system";           ///< Its system's identifier, or `null`.
constexpr std::string_view kKeyMachine = "machine";         ///< The machine a fresh configuration describes, which a copy never has: `null`.
constexpr std::string_view kKeyStartedAt = "started_at";    ///< When it started, in seconds.
constexpr std::string_view kKeyFinishedAt = "finished_at";  ///< When it ended, or `null` while it runs.
constexpr std::string_view kKeyOk = "ok";                   ///< Whether it went through, or `null` while it runs.
constexpr std::string_view kKeyStep = "step";               ///< The step.
constexpr std::string_view kKeyDone = "done";               ///< Which step it is at, from `1`; in `part`, the bytes written.
constexpr std::string_view kKeyOf = "of";                   ///< How many steps there are; in `part`, the bytes in all.
constexpr std::string_view kKeyPart = "part";               ///< How far the step is, or `null` once it ended.
constexpr std::string_view kKeyDoing = "doing";             ///< In `part`, what the step does.
constexpr std::string_view kKeyFailed = "failed";           ///< Why it failed, or `null`.
constexpr std::string_view kKeyReason = "reason";           ///< In `failed`, the told reason.
constexpr std::string_view kKeyName = "name";               ///< In `failed`, the system's name.
constexpr std::string_view kKeyFree = "free";               ///< In `failed`, the free bytes.
constexpr std::string_view kKeyNeeded = "needed";           ///< In `failed`, the bytes the copy needs.
constexpr std::string_view kKeyUndone = "undone";           ///< The steps a failure reversed.
constexpr std::string_view kKeyChanged = "changed";         ///< The steps that changed the card.

/**
 * @brief A byte count as the JSON writer's whole number.
 * @param bytes Any count of a card's bytes, which stays far below the writer's largest number.
 * @return The count.
 */
std::int64_t Bytes(std::uint64_t bytes) { return static_cast<std::int64_t>(bytes); }

}  // namespace

std::int64_t CopyJob::Seconds(double now) { return static_cast<std::int64_t>(std::floor(now)); }

std::int64_t CopyJob::FinishSeconds(double now) const { return std::max(Seconds(now), m_nStartedAt); }

void CopyJob::RemoveLeftovers(next::CardFolder &scratch) {
  if (m_pStore->List(kBackupsPath, scratch)) {
    for (const std::string_view name : scratch.Names()) {
      const std::optional<TextLine> left = name.ends_with(kUnfinishedSuffix) ? PathIn(kBackupsPath, name) : std::nullopt;
      if (left) {
        m_pStore->Remove(left->View());
      }
    }
  }
  m_pStore->Remove(m_Writing.View());
}

CopyJob::Failure CopyJob::Prepare(std::string_view backup, next::CardFolder &scratch) {
  if (m_pSystem == nullptr) {
    return Failure::Of(kReasonNoSystemNamed);
  }
  const bool restoring = m_Kind == CopyKind::kRestore;
  std::optional<TextLine> copy;
  if (restoring) {
    const bool listed = IsCardName(backup) && backup.ends_with(kDiskSuffix) && m_pStore->List(kBackupsPath, scratch) && scratch.Find(backup);
    copy = listed ? PathIn(kBackupsPath, backup) : std::nullopt;
    if (!copy) {
      return Failure::Of(kReasonNoSuchCopy);
    }
  }
  const std::optional<TextLine> disk = DiskOf(*m_pStore, *m_pSystem, scratch);
  if (!disk) {
    return Failure::OfSystem(kReasonSystemIsNotHere);
  }
  if (InADrive(m_pStore->ReadSlots(), disk->View())) {
    return Failure::Of(kReasonMachineIsRunning);
  }
  m_Source = restoring ? *copy : *disk;
  if (restoring) {
    m_Target = *disk;
  } else if (const std::optional<TextLine> target = PathIn(kBackupsPath, NextCopyName(*m_pStore, *m_pSystem, scratch).View())) {
    m_Target = *target;
  } else {
    return Failure::OfSystem(kReasonCannotCopy);
  }
  const std::optional<TextLine> writing = UnfinishedPath(m_Target.View());
  if (!writing) {
    return Failure::OfSystem(kReasonCannotCopy);
  }
  m_Writing = *writing;
  RemoveLeftovers(scratch);
  const std::optional<std::uint64_t> total = m_pStore->OpenSource(m_Source.View());
  if (!total) {
    return Failure::OfSystem(kReasonCannotCopy);
  }
  m_nTotal = *total;
  const std::optional<std::uint64_t> free = m_pStore->FreeBytes();
  if (free && *free < m_nTotal + kSpareBytes) {
    return {.reason = kReasonNoRoom, .with_name = true, .with_room = true, .free = *free, .needed = m_nTotal + kSpareBytes};
  }
  if ((!restoring && !m_pStore->MakeFolder(kBackupsPath)) || !m_pStore->OpenTarget(m_Writing.View())) {
    return Failure::OfSystem(kReasonCannotCopy);
  }
  m_bWriting = true;
  m_bChanged = true;
  return Failure{};
}

void CopyJob::Start(CopyKind kind, const KnownSystem *system, std::string_view backup, double now, next::CardFolder &scratch) {
  // Each record starts later than the last, so a page that watches the record tells a new copy from the one before.
  m_nStartedAt = m_State == CopyState::kNone ? Seconds(now) : std::max(Seconds(now), m_nStartedAt + 1);
  m_Kind = kind;
  m_pSystem = system;
  m_Source = TextLine{};
  m_Target = TextLine{};
  m_Writing = TextLine{};
  m_nTotal = 0;
  m_nDone = 0;
  m_bWriting = false;
  m_bChanged = false;
  m_bUndone = false;
  m_bOk = false;
  m_Failure = Failure{};
  m_nFinishedAt = 0;
  m_State = CopyState::kRunning;
  const Failure failure = Prepare(backup, scratch);
  if (!failure.reason.empty()) {
    Fail(failure, now);
  }
}

void CopyJob::Fail(const Failure &failure, double now) {
  static_cast<void>(m_pStore->CloseCopy());
  if (m_bWriting) {
    m_pStore->Remove(m_Writing.View());
    m_bUndone = true;
    m_bWriting = false;
  }
  m_Failure = failure;
  m_bOk = false;
  m_nFinishedAt = FinishSeconds(now);
  m_State = CopyState::kFinished;
}

void CopyJob::Complete(double now) {
  const bool closed = m_pStore->CloseCopy();
  if (!closed || m_nDone != m_nTotal || !m_pStore->Replace(m_Writing.View(), m_Target.View())) {
    Fail(Failure::OfSystem(kReasonCannotCopy), now);
    return;
  }
  m_bWriting = false;
  m_bOk = true;
  m_nFinishedAt = FinishSeconds(now);
  m_State = CopyState::kFinished;
}

void CopyJob::Tick(double now) {
  for (std::size_t piece = 0; piece < kCopyPiecesPerTick && m_State == CopyState::kRunning; ++piece) {
    const std::optional<std::size_t> read = m_pStore->ReadSource(m_Piece);
    if (read && *read == 0) {
      Complete(now);
    } else if (!read || *read > m_Piece.size() || !m_pStore->WriteTarget(std::span<const char>(m_Piece).first(*read))) {
      Fail(Failure::OfSystem(kReasonCannotCopy), now);
    } else {
      m_nDone += *read;
    }
  }
}

void CopyJob::WriteRecord(json::Writer &out) const {
  const bool running = m_State == CopyState::kRunning;
  const std::string_view step = m_Kind == CopyKind::kRestore ? kStepPutBack : kStepCopy;
  out.BeginObject();
  out.Key(kKeyDo);
  out.String(m_Kind == CopyKind::kRestore ? kJobRestore : kJobBackUp);
  out.Key(kKeySystem);
  if (m_pSystem != nullptr) {
    out.String(m_pSystem->identifier);
  } else {
    out.Null();
  }
  out.Key(kKeyMachine);
  out.Null();
  out.Key(kKeyStartedAt);
  out.Integer(m_nStartedAt);
  out.Key(kKeyFinishedAt);
  if (running) {
    out.Null();
  } else {
    out.Integer(m_nFinishedAt);
  }
  out.Key(kKeyOk);
  if (running) {
    out.Null();
  } else {
    out.Bool(m_bOk);
  }
  out.Key(kKeyStep);
  out.String(step);
  out.Key(kKeyDone);
  out.Integer(kSteps);
  out.Key(kKeyOf);
  out.Integer(kSteps);
  out.Key(kKeyPart);
  if (running) {
    out.BeginObject();
    out.Key(kKeyDone);
    out.Integer(Bytes(m_nDone));
    out.Key(kKeyOf);
    out.Integer(Bytes(m_nTotal));
    out.Key(kKeyDoing);
    out.String(kDoingCopying);
    out.EndObject();
  } else {
    out.Null();
  }
  out.Key(kKeyFailed);
  if (running || m_bOk) {
    out.Null();
  } else {
    out.BeginObject();
    out.Key(kKeyStep);
    out.String(step);
    out.Key(kKeyReason);
    out.String(m_Failure.reason);
    if (m_Failure.with_name && m_pSystem != nullptr) {
      out.Key(kKeyName);
      out.String(m_pSystem->name);
    }
    if (m_Failure.with_room) {
      out.Key(kKeyFree);
      out.Integer(Bytes(m_Failure.free));
      out.Key(kKeyNeeded);
      out.Integer(Bytes(m_Failure.needed));
    }
    out.EndObject();
  }
  out.Key(kKeyUndone);
  out.BeginArray();
  if (m_bUndone) {
    out.String(step);
  }
  out.EndArray();
  out.Key(kKeyChanged);
  out.BeginArray();
  if (m_bChanged) {
    out.String(step);
  }
  out.EndArray();
  out.EndObject();
}

}  // namespace prvsly::admin
