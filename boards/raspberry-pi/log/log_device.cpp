/**
 * @file log_device.cpp
 * @brief The log's way out: see `log_device.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/log/log_device.hpp"
#include "boards/raspberry-pi/log/log_route.hpp"

#include "core/log/log_sync.hpp"
#include "core/log/serial_text.hpp"
#include "core/text/text_line.hpp"
#include "core/concurrency/turn.hpp"

// `PRVSLY_TEST_API`, which `scripts/build/kernel.mk` writes into `build/<board>/prvsly_test_api.h`: `1` defines the
// slow log write (`log_hold.hpp`) at the end of this file, `0` leaves it out.
#ifndef PRVSLY_TEST_API
#include "prvsly_test_api.h"
#endif

#if PRVSLY_TEST_API
#include "boards/raspberry-pi/log/log_hold.hpp"

#include <circle/timer.h>
#endif

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <limits>
#include <string_view>

namespace prvsly {

namespace {

/// How long the panic handler waits for the file's turn while another core
/// writes: `2` s, longer than the longest piece and sync measured on a Pi 5,
/// 734 ms, and short enough that a Pi whose holder hangs still halts soon.
constexpr std::chrono::seconds kPanicTurnWait{2};

// Interrupts and every core read the destination, so it must never take a lock.
static_assert(std::atomic<LogDestination>::is_always_lock_free);

/** @brief Holds a spin lock while it lives. */
class SpinLockHeld {
public:
  /**
   * @brief Acquires the lock, waiting while another core holds it.
   * @param lock The lock, which must outlive this.
   */
  explicit SpinLockHeld(CSpinLock &lock) : m_pLock(&lock) { m_pLock->Acquire(); }

  /** @brief Releases the lock. */
  ~SpinLockHeld() { m_pLock->Release(); }

  SpinLockHeld(const SpinLockHeld &) = delete;
  SpinLockHeld &operator=(const SpinLockHeld &) = delete;
  SpinLockHeld(SpinLockHeld &&) = delete;
  SpinLockHeld &operator=(SpinLockHeld &&) = delete;

private:
  CSpinLock *m_pLock;  ///< The lock held.
};

#if PRVSLY_TEST_API
/**
 * @brief The milliseconds of the slow write `log_hold::Request()` asked for and `log_hold::TakeIfRequested()` has not
 *        taken yet; `0`, the default, while none waits.
 *
 * The test route asks for it without a log device at hand, so it lives here, in this function alone.
 *
 * @return It, `0` at the start.
 */
std::atomic<std::uint32_t> &HoldMs() {
  static std::atomic<std::uint32_t> ms{0};
  return ms;
}
#endif

}  // namespace

bool LogDevice::SetDestination(LogDestination destination) {
  const Turn turn = Turn::Take(m_FileTurn);
  if (destination == GetDestination()) {
    return true;
  }
  // Queueing stops before the queue is written out.
  if (destination != LogDestination::File) {
    m_Destination.store(destination, std::memory_order_release);
    CloseFile();
    return true;
  }
  CloseFile();
  if (!OpenFile()) {
    m_Destination.store(LogDestination::Off, std::memory_order_release);
    TextLine message;
    message << "Cannot open " << kLogFilePath << "\n";
    const std::string_view text = message.View();
    WriteSerial(std::span<const char>(text.data(), text.size()));
    return false;
  }
  m_LastSync.store(ClockNow(), std::memory_order_relaxed);
  m_Destination.store(LogDestination::File, std::memory_order_release);
  return true;
}

int LogDevice::Write(const void *buffer, size_t count) {
  const LogRoute route = RouteFor(GetDestination());
  if (route.serial) {
    WriteSerial(std::span<const char>(static_cast<const char *>(buffer), count));
  }
  if (route.file) {
    WriteFile(std::span<const char>(static_cast<const char *>(buffer), count));
  }
  return static_cast<int>(std::min(count, static_cast<size_t>(std::numeric_limits<int>::max())));
}

void LogDevice::WriteSerial(std::span<const char> text) {
  // The log has nowhere to say that the port failed.
  static_cast<void>(serial_text::SendWhole(
      text, [this](std::span<const char> piece) { return m_pSerial->Write(piece.data(), piece.size()); }));
}

void LogDevice::WriteFile(std::span<const char> text) {
  if (GetDestination() != LogDestination::File) {
    return;
  }
  const SpinLockHeld held(m_QueueLock);
  static_cast<void>(m_Queue.Push(text));  // What doesn't fit is counted, and reported in the file.
  NoteQueue();
}

bool LogDevice::Drain() {
  // Core 3 calls this before each of its waits, and a look that took the
  // file's turn or the queue's lock ended that wait at once: 570 000 rounds a
  // second on a Pi 5 with 3 000 events sent (#576). `HasWork()` only reads.
  if (!HasWork()) {
    return false;
  }
  const Turn turn = Turn::TryTake(m_FileTurn);
  if (!turn.Held() || !m_File.IsOpen()) {
    return false;
  }
  if (QueuePending()) {
    WritePiece();
    return true;
  }
  return SyncWhenIdle();
}

bool LogDevice::HasWork() const {
  return GetDestination() == LogDestination::File &&
         (QueuePending() || log_sync::DueWhenIdle(m_bUnsynced.load(std::memory_order_relaxed), SinceSync()));
}

void LogDevice::Flush() {
  const Turn turn = Turn::TryTake(m_FileTurn);
  if (turn.Held()) {
    WriteOut();
  }
}

void LogDevice::FlushAfterPanic() {
  const ClockTicks start = ClockNow();
  const Turn turn = Turn::TakeUntil(m_FileTurn, [start] { return ClockNow() - start >= kPanicTurnWait; });
  if (turn.Held()) {
    WriteOut();
  }
}

void LogDevice::WriteOut() {
  while (m_File.IsOpen() && QueuePending()) {
    WritePiece();
  }
  if (m_File.IsOpen() && m_File.Sync() == card::Result::Ok) {
    m_LastSync.store(ClockNow(), std::memory_order_relaxed);
    m_bUnsynced.store(false, std::memory_order_relaxed);
  }
}

void LogDevice::Close() {
  const Turn turn = Turn::Take(m_FileTurn);
  CloseFile();
}

std::optional<std::uint32_t> CardLogFiles::OpenToAppend() {
  if (m_pFile->Open(kLogFilePath, card::Mode::Append) != card::Result::Ok) {
    return std::nullopt;
  }
  return m_pFile->Size();
}

bool CardLogFiles::KeepAsOlder() {
  if (m_pFile->IsOpen()) {
    // What it holds is written out by the close; a close that fails leaves a file the rename keeps all the same.
    static_cast<void>(m_pFile->Close());
  }
  const card::Result removed = card::Remove(kOlderLogFilePath);
  return (removed == card::Result::Ok || removed == card::Result::NotFound) && card::Rename(kLogFilePath, kOlderLogFilePath) == card::Result::Ok;
}

bool CardLogFiles::StartAnew() { return m_pFile->Open(kLogFilePath, card::Mode::Write) == card::Result::Ok; }

bool CardLogFiles::Append(std::span<const char> text) { return m_pFile->Write(text) == card::Result::Ok; }

bool LogDevice::OpenFile() { return m_Rotation.Open() && m_File.IsOpen(); }

void LogDevice::CloseFile() {
  while (m_File.IsOpen() && QueuePending()) {
    WritePiece();
  }
  if (m_File.IsOpen()) {
    // The log has nowhere left to say that closing failed.
    static_cast<void>(m_File.Close());
  }
  const SpinLockHeld held(m_QueueLock);
  m_Queue.Clear();
  NoteQueue();
}

void LogDevice::WritePiece() {
#if PRVSLY_TEST_API
  log_hold::TakeIfRequested();
#endif
  std::size_t count = 0;
  std::size_t dropped = 0;
  {
    const SpinLockHeld held(m_QueueLock);
    count = m_Queue.Take(m_Piece);
    // A piece that isn't full emptied the queue: what it dropped comes after.
    if (count < m_Piece.size()) {
      dropped = m_Queue.TakeDropped();
    }
    NoteQueue();
  }
  bool ok = count == 0 || m_Rotation.Write(std::span<const char>{m_Piece}.first(count));
  if (ok && dropped != 0) {
    ok = WriteDroppedNote(dropped);
  }
  m_bUnsynced.store(true, std::memory_order_relaxed);
  if (ok && log_sync::DueWhileWriting(SinceSync())) {
    ok = m_File.Sync() == card::Result::Ok;
    m_bUnsynced.store(!ok, std::memory_order_relaxed);
    m_LastSync.store(ClockNow(), std::memory_order_relaxed);
  }
  if (!ok) {
    Fail();
  }
}

bool LogDevice::SyncWhenIdle() {
  if (!log_sync::DueWhenIdle(m_bUnsynced.load(std::memory_order_relaxed), SinceSync())) {
    return false;
  }
  if (m_File.Sync() == card::Result::Ok) {
    m_bUnsynced.store(false, std::memory_order_relaxed);
  }
  m_LastSync.store(ClockNow(), std::memory_order_relaxed);
  return true;
}

ClockTicks LogDevice::SinceSync() const { return ClockNow() - m_LastSync.load(std::memory_order_relaxed); }

bool LogDevice::WriteDroppedNote(std::size_t dropped) {
  TextLine note;
  note << "[" << dropped << " bytes of log lost]\n";
  const std::string_view text = note.View();
  return m_Rotation.Write(text);
}

void LogDevice::Fail() {
  m_Destination.store(LogDestination::Off, std::memory_order_release);
  // The file already failed; closing it is all that is left to try.
  static_cast<void>(m_File.Close());
}

bool LogDevice::QueuePending() const { return m_bQueued.load(std::memory_order_acquire); }

void LogDevice::NoteQueue() { m_bQueued.store(m_Queue.Pending(), std::memory_order_release); }

#if PRVSLY_TEST_API
bool log_hold::Request(std::uint32_t ms) {
  std::uint32_t none = 0;
  return HoldMs().compare_exchange_strong(none, ms, std::memory_order_acq_rel);
}

void log_hold::TakeIfRequested() {
  const std::uint32_t ms = HoldMs().exchange(0, std::memory_order_acq_rel);
  if (ms != 0) {
    CTimer::SimpleMsDelay(ms);
  }
}
#endif

}  // namespace prvsly
