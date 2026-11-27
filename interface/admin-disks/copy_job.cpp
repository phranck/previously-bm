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

#include <optional>
#include <span>

namespace prvsly::admin {

namespace {

constexpr std::string_view kStepCopy = "copy";         ///< The one step of `kJobBackUp`, as the Python helper names it.
constexpr std::string_view kStepPutBack = "put-back";  ///< The one step of `kJobRestore`.
constexpr std::string_view kDoingCopying = "copying";  ///< What either step does while it runs, which the page says in words as `installer.doing.copying`.

}  // namespace

CopyState CopyJob::State() const {
  if (m_Record.job.empty()) {
    return CopyState::kNone;
  }
  return m_Record.running ? CopyState::kRunning : CopyState::kFinished;
}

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

JobFailure CopyJob::Prepare(std::string_view backup, next::CardFolder &scratch) {
  const KnownSystem *system = m_Record.system;
  if (system == nullptr) {
    return JobFailure::Of(kReasonNoSystemNamed);
  }
  const bool restoring = m_Record.job == kJobRestore;
  std::optional<TextLine> copy;
  if (restoring) {
    const bool listed = IsCardName(backup) && backup.ends_with(kDiskSuffix) && m_pStore->List(kBackupsPath, scratch) && scratch.Find(backup);
    copy = listed ? PathIn(kBackupsPath, backup) : std::nullopt;
    if (!copy) {
      return JobFailure::Of(kReasonNoSuchCopy);
    }
  }
  const std::optional<TextLine> disk = DiskOf(*m_pStore, *system, scratch);
  if (!disk) {
    return JobFailure::OfSystem(kReasonSystemIsNotHere);
  }
  if (InADrive(m_pStore->ReadSlots(), disk->View())) {
    return JobFailure::Of(kReasonMachineIsRunning);
  }
  m_Disk = *disk;
  m_Source = restoring ? *copy : *disk;
  if (restoring) {
    m_Target = *disk;
  } else if (const std::optional<TextLine> target = PathIn(kBackupsPath, NextCopyName(*m_pStore, *system, scratch).View())) {
    m_Target = *target;
  } else {
    return JobFailure::OfSystem(kReasonCannotCopy);
  }
  const std::optional<TextLine> writing = UnfinishedPath(m_Target.View());
  if (!writing) {
    return JobFailure::OfSystem(kReasonCannotCopy);
  }
  m_Writing = *writing;
  RemoveLeftovers(scratch);
  const std::optional<std::uint64_t> total = m_pStore->OpenSource(m_Source.View());
  if (!total) {
    return JobFailure::OfSystem(kReasonCannotCopy);
  }
  m_Record.part_of = *total;
  const std::optional<std::uint64_t> free = m_pStore->FreeBytes();
  if (free && *free < *total + kSpareBytes) {
    return JobFailure::OfRoom(kReasonNoRoom, *free, *total + kSpareBytes);
  }
  if ((!restoring && !m_pStore->MakeFolder(kBackupsPath)) || !m_pStore->OpenTarget(m_Writing.View())) {
    return JobFailure::OfSystem(kReasonCannotCopy);
  }
  m_bWriting = true;
  m_Record.changed = true;
  return JobFailure{};
}

void CopyJob::Start(CopyKind kind, const KnownSystem *system, std::string_view backup, std::int64_t started_at, double now, next::CardFolder &scratch) {  // NOLINT(bugprone-easily-swappable-parameters): the record's start in whole seconds, then the clock's time
  const bool restoring = kind == CopyKind::kRestore;
  m_Record = JobRecord::Begun(restoring ? kJobRestore : kJobBackUp, system, restoring ? kStepPutBack : kStepCopy, started_at);
  m_Record.doing = kDoingCopying;
  m_Source = TextLine{};
  m_Target = TextLine{};
  m_Writing = TextLine{};
  m_Disk = TextLine{};
  m_bWriting = false;
  EndPlacing();
  const JobFailure failure = Prepare(backup, scratch);
  if (!failure.reason.empty()) {
    Fail(failure, now);
  }
}

void CopyJob::Fail(const JobFailure &failure, double now) {
  EndPlacing();
  static_cast<void>(m_pStore->CloseCopy());
  if (m_bWriting) {
    m_pStore->Remove(m_Writing.View());
    m_Record.undone = true;
    m_bWriting = false;
  }
  m_Record.Fail(failure, now);
}

void CopyJob::Complete(double now) {
  const bool closed = m_pStore->CloseCopy();
  if (!closed || m_Record.part_done != m_Record.part_of) {
    Fail(JobFailure::OfSystem(kReasonCannotCopy), now);
    return;
  }
  m_bPlacing = true;
  Place(now);
}

void CopyJob::Place(double now) {
  if (!m_bPlaceAsked) {
    m_bPlaceAsked = m_pStore->RequestPlace(m_Writing.View(), m_Target.View(), m_Disk.View());
    if (!m_bPlaceAsked) {
      return;
    }
  }
  switch (m_pStore->TakePlaceOutcome()) {
    case PlaceOutcome::kWaits:
      return;
    case PlaceOutcome::kDone:
      m_bWriting = false;
      EndPlacing();
      m_Record.Succeed(now);
      return;
    case PlaceOutcome::kHeld:
      Fail(JobFailure::Of(kReasonMachineIsRunning), now);
      return;
    case PlaceOutcome::kNone:
    case PlaceOutcome::kFailed:
      break;
  }
  Fail(JobFailure::OfSystem(kReasonCannotCopy), now);
}

void CopyJob::EndPlacing() {
  m_bPlacing = false;
  m_bPlaceAsked = false;
}

void CopyJob::Tick(double now) {
  if (m_bPlacing) {
    Place(now);
    return;
  }
  for (std::size_t piece = 0; piece < kCopyPiecesPerTick && m_Record.running && !m_bPlacing; ++piece) {
    const std::optional<std::size_t> read = m_pStore->ReadSource(m_Piece);
    if (read && *read == 0) {
      Complete(now);
    } else if (!read || *read > m_Piece.size() || !m_pStore->WriteTarget(std::span<const char>(m_Piece).first(*read))) {
      Fail(JobFailure::OfSystem(kReasonCannotCopy), now);
    } else {
      m_Record.part_done += *read;
    }
  }
}

}  // namespace prvsly::admin
