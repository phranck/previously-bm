/**
 * @file log_device.hpp
 * @brief Where Circle's log and stdio go: the serial port, the log file on
 *        the SD card, or nowhere, one of them at a time
 *        (`log_route.hpp`).
 *
 * Text comes in on any core and from interrupts (`Write()`). For the file it
 * is queued (`log_queue.hpp`) and written out by `Flush()`, which core 0
 * calls during start up, and once the emulator runs by `Drain()`, which core
 * 3 calls between core 0's card calls (`prvsly::EmulatorCores::Run()`).
 * Core 0 wakes core 3 for it while `HasWork()` says so, and never writes the
 * file itself then, so neither the emulator's frames on core 1 nor core 0's
 * loop wait for the card. The panic handler writes the rest with
 * `FlushAfterPanic()` before the Pi halts. Whoever writes the file holds its
 * turn (`turn.hpp`): a drain or flush that finds another core writing skips
 * rather than waits, and no part of the file's state is touched by two
 * cores at once. The text leaves the queue in the order it came, one piece
 * after the other. FatFs locks the card's volume on its own
 * (`FF_FS_REENTRANT`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_LOG_LOG_DEVICE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_LOG_LOG_DEVICE_HPP_

#include "core/log/log_queue.hpp"
#include "core/log/log_rotation.hpp"

#include "boards/raspberry-pi/circle/clock.hpp"
#include "boards/raspberry-pi/log/log_destination.hpp"
#include "boards/raspberry-pi/log/paths.hpp"
#include "boards/raspberry-pi/storage/card.hpp"

#include <circle/device.h>
#include <circle/spinlock.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

/**
 * @brief During start up, writes the log to the card if it goes to the
 *        file; afterwards does nothing. Defined by the kernel
 *        (`boards/raspberry-pi/kernel/pi_kernel.cpp`), which knows when the
 *        start ends; the display's start calls it
 *        (`boards/raspberry-pi/picture/video_output.cpp`), and `main()`
 *        before the cores halt after a failed start
 *        (`boards/raspberry-pi/kernel/boot.cpp`).
 */
void FlushStartupLog();

namespace prvsly {

/// The most the log file holds: `1048576` bytes, 1 MiB, so the card holds at
/// most twice that of log, with the older file. A start that finds the file
/// at the limit or past it, and a write that would take it past, keep it as
/// the older file first. While a download holds either file, the card refuses
/// that, and the log file grows on to twice the limit at most
/// (`LogRotation`), so the card then holds 4 MiB of log at most.
inline constexpr std::uint32_t kLogFileLimitBytes = 1024 * 1024;

/** @brief The log file and its older file on the card, as `LogRotation` asks them. */
class CardLogFiles final : public LogFiles {
public:
  /**
   * @brief The files, written through a file the log device holds.
   * @param file The log device's file; it outlives this.
   */
  explicit CardLogFiles(card::File &file) : m_pFile(&file) {}

  /**
   * @brief Opens `kLogFilePath` to write at its end, made if it is not there.
   * @return Its size; `std::nullopt` if the card refused.
   */
  [[nodiscard]] std::optional<std::uint32_t> OpenToAppend() override;

  /**
   * @brief Closes the log file, removes `kOlderLogFilePath` and renames the log file to it.
   * @return `true` once renamed; `false` if the card refused a step.
   */
  [[nodiscard]] bool KeepAsOlder() override;

  /**
   * @brief Opens `kLogFilePath` empty, made or emptied.
   * @return `true` once it is open; `false` otherwise.
   */
  [[nodiscard]] bool StartAnew() override;

  /**
   * @brief Writes text at the log file's end.
   * @param text The text.
   * @return `true` once all of it is written; `false` otherwise.
   */
  [[nodiscard]] bool Append(std::span<const char> text) override;

private:
  card::File *m_pFile;  ///< The log device's file, from the constructor.
};

/**
 * @brief The log's way out: the serial port, the log file, or nowhere.
 *
 * The kernel holds one (`Kernel::m_Log` in
 * `boards/raspberry-pi/kernel/pi_kernel.hpp`), which Circle's logger and
 * stdio write to.
 */
class LogDevice : public CDevice {
public:
  /**
   * @brief A log that goes to the serial port until told otherwise.
   * @param serial The serial port, GPIO14 and GPIO15.
   */
  explicit LogDevice(CDevice *serial) : m_pSerial(serial) {}

  ~LogDevice() override = default;
  LogDevice(const LogDevice &) = delete;
  LogDevice &operator=(const LogDevice &) = delete;
  LogDevice(LogDevice &&) = delete;
  LogDevice &operator=(LogDevice &&) = delete;

  /**
   * @brief Changes where the log goes. Opening the file uses FatFs, so
   *        this runs at start up or on core 1; it waits for the file's
   *        turn.
   *
   * The kernel calls it once, as it starts, by `enable_logging`
   * (`Kernel::SetLogDestination`). Leaving the file writes out what was
   * queued, closes the file and forgets the rest. Switching to the file
   * opens it to append; one that has reached `kLogFileLimitBytes` is kept
   * as `kOlderLogFilePath` and started anew (`LogRotation::Open()`). A file
   * that cannot be opened says so on the serial port.
   *
   * @param destination `LogDestination::Off` drops every line,
   *        `LogDestination::Uart` sends them to the serial port, and
   *        `LogDestination::File` to the file only. The one the log already
   *        has changes nothing.
   * @return `true` once the log goes there, also when it already did;
   *         `false`, with the log off, if the file cannot be opened.
   */
  bool SetDestination(LogDestination destination);

  /**
   * @brief Where the log goes; any core.
   * @return `LogDestination::Uart` until the kernel sets it, then the one
   *         it set, and `LogDestination::Off` once the file failed.
   */
  [[nodiscard]] LogDestination GetDestination() const { return m_Destination.load(std::memory_order_acquire); }

  /**
   * @brief Writes text to the serial port, or queues it for the file, by
   *        where the log goes (`RouteFor()`); any core, also from
   *        interrupts.
   *
   * With the log off nothing goes anywhere. Text that doesn't fit the
   * queue is counted, and the file later says how many bytes were lost.
   *
   * @param buffer The text, any bytes.
   * @param count Its length in bytes, any.
   * @return @p count, or the largest `int` if it is larger: the text counts
   *         as written wherever the log goes.
   */
  int Write(const void *buffer, size_t count) override;

  /**
   * @brief Queues text for the file only; nothing if the log does not go
   *        to the file. Any core, also from interrupts.
   *
   * The kernel copies what Circle's logger held since the Pi started into
   * the file this way, once, as the log turns to the file.
   *
   * @param text The text, any bytes; what doesn't fit the queue's
   *        `kQueueBytes` is counted as lost.
   */
  void WriteFile(std::span<const char> text);

  /**
   * @brief Writes a piece of the queue to the file, at most `kPieceBytes`,
   *        or syncs it once the queue is empty and the idle sync is due
   *        (`log_sync::DueWhenIdle()`), unless another core is writing the
   *        file. Does nothing while no file is open.
   *
   * Core 3 calls it once the emulator runs, again and again while it
   * returns `true`, and looks for core 0's card call between two calls.
   * With nothing to do (`HasWork()`) it returns before it takes the file's
   * turn, so it only reads, and core 3's next wait for an event lasts.
   *
   * @return `true` if it wrote a piece or synced, so there may be more to
   *         do; `false` if another core had the file, no file is open, or
   *         nothing was due.
   */
  bool Drain();

  /**
   * @brief Whether `Drain()` has something to do: the log goes to the file,
   *        and text is queued or the idle sync is due
   *        (`log_sync::DueWhenIdle()`). Any core.
   *
   * Core 0 asks it each round of its loop and wakes core 3 while it says
   * so (`prvsly::Kernel::Run()`), and `Drain()` asks it first, so core 3
   * is woken only for a piece or a sync it then writes. It reads atomics
   * only and takes neither the file's turn nor the queue's lock.
   *
   * @return `true` if so; `false` if the log does not go to the file, or
   *         nothing is queued and no sync is due.
   */
  [[nodiscard]] bool HasWork() const;

  /**
   * @brief Writes everything queued to the file and syncs it, unless
   *        another core is writing the file.
   *
   * The kernel calls it between the steps of its start, and
   * `FlushStartupLog()` during the display's start and after a failed start.
   */
  void Flush();

  /**
   * @brief Writes everything queued to the file and syncs it; the panic
   *        handler, before the cores halt.
   *
   * The other cores still run during the handler, and core 3 may be writing
   * a piece, so it waits for the file's turn up to 2 s (`kPanicTurnWait`).
   * Where the panic hit the core that holds the turn, the wait ends without
   * it and the queue stays unwritten, since that core's write never ends.
   */
  void FlushAfterPanic();

  /**
   * @brief Writes everything queued and closes the file, before a reboot
   *        or power off; waits for the file's turn. Lines written after it
   *        go nowhere while the log goes to the file.
   */
  void Close();

private:
  /// The queue between the cores: `32768` bytes. Text beyond what it holds
  /// is dropped and counted, and the file says `"["` with the bytes and
  /// `" bytes of log lost]"` once the queue has been written out. A larger
  /// queue loses less while the file can't keep up.
  static constexpr std::size_t kQueueBytes = 32768;
  /// What one `Drain()` writes at most: `1024` bytes, so a card call of core
  /// 0's waits on core 3 for a piece at most. `Flush()` and `Close()` write
  /// piece after piece of this size until the queue is empty.
  static constexpr std::size_t kPieceBytes = 1024;

  /**
   * @brief Writes text to the serial port, all of it; any core, also from
   *        interrupts.
   *
   * Each line feed goes out as a line feed and a carriage return, and while
   * the port's transmit buffer is full the call waits until the port has
   * made room for the rest (`serial_text::SendWhole()`), so no text is lost.
   * The port's interrupt empties the buffer, and each call moves what it
   * holds on as well, so the text goes out also where interrupts are masked.
   *
   * @param text The text, any bytes.
   */
  void WriteSerial(std::span<const char> text);

  /**
   * @brief Writes everything queued to the file and syncs it. Needs the
   *        file's turn; `Flush()` and `FlushAfterPanic()` share it.
   */
  void WriteOut();

  /**
   * @brief Opens the log file to append to it; one that has reached
   *        `kLogFileLimitBytes` is kept as `kOlderLogFilePath` and started
   *        anew (`LogRotation::Open()`). Needs the file's turn.
   * @return `true` if it is open, `false` if the card refused.
   */
  bool OpenFile();

  /**
   * @brief Writes everything queued, closes the file and empties the queue,
   *        the count of bytes lost too. Needs the file's turn.
   */
  void CloseFile();

  /**
   * @brief Writes a piece of the queue, and what it dropped once it is
   *        empty, through `m_Rotation`, which keeps a file the piece would
   *        take past `kLogFileLimitBytes` as the older file first; syncs the file once
   *        the last sync is `log_sync::kWhileWriting` old
   *        (`log_sync::DueWhileWriting()`). A write or sync that fails turns the log
   *        off (`Fail()`). Needs the file's turn.
   */
  void WritePiece();

  /**
   * @brief Syncs the file once it was written since its last sync and that
   *        sync is `log_sync::kWhenIdle` old (`log_sync::DueWhenIdle()`).
   *        Needs the file's turn.
   * @return `true` if it synced, whether the card took the sync or not;
   *         `false` if the file was synced already or the sync is not due.
   */
  bool SyncWhenIdle();

  /**
   * @brief Writes a line saying how much of the log was lost:
   *        `"[N bytes of log lost]"`. Needs the file's turn.
   * @param dropped The bytes lost, more than `0`.
   * @return `true` if it was written, `false` if the card refused.
   */
  bool WriteDroppedNote(std::size_t dropped);

  /**
   * @brief Turns the log off after the file failed, and closes it. Needs
   *        the file's turn.
   */
  void Fail();

  /**
   * @brief Whether the queue holds text or a drop to report; any core,
   *        without the queue's lock (`m_bQueued`).
   * @return `true` if so, `false` if it is empty and nothing was lost.
   */
  [[nodiscard]] bool QueuePending() const;

  /**
   * @brief Writes into `m_bQueued` whether the queue holds text or a drop
   *        to report. Needs `m_QueueLock`, after each change to the queue.
   */
  void NoteQueue();

  /**
   * @brief How long ago the file was last synced, or opened; any core.
   * @return The time since `m_LastSync`.
   */
  [[nodiscard]] ClockTicks SinceSync() const;

  /// The serial port; every line goes there with `LogDestination::Uart`, and
  /// with `LogDestination::File` only the note that the file cannot be
  /// opened.
  CDevice *m_pSerial;
  /// Where the log goes: `LogDestination::Uart` at the start. Any core and
  /// interrupts read it, so it is lock free (`static_assert` in
  /// `log_device.cpp`).
  std::atomic<LogDestination> m_Destination{LogDestination::Uart};
  /// Guards `m_Queue`, from interrupts too.
  CSpinLock m_QueueLock;
  /// Text for the file, up to `kQueueBytes`; empty at the start.
  LogQueue<kQueueBytes> m_Queue;
  /// Whether `m_Queue` holds text or a drop to report; `false` at the start.
  /// Written under `m_QueueLock` after each change to the queue
  /// (`NoteQueue()`), and read without it (`QueuePending()`).
  std::atomic<bool> m_bQueued{false};
  /// Set while a core has the members below; clear at the start.
  std::atomic_flag m_FileTurn;
  /// The log file, while open; closed at the start.
  card::File m_File;
  /// The log file and its older file on the card, over `m_File`.
  CardLogFiles m_Files{m_File};
  /// What keeps the log file within `kLogFileLimitBytes`; every write to the file goes through it.
  LogRotation m_Rotation{m_Files, kLogFileLimitBytes};
  /// What the holder is writing, `kPieceBytes`; all `0` at the start.
  std::array<char, kPieceBytes> m_Piece{};
  /// When the file was last synced, or opened; `0` at the start. The holder
  /// of the turn writes it, and `HasWork()` reads it on core 0.
  std::atomic<ClockTicks> m_LastSync{ClockTicks{}};
  /// Whether the file was written to since then; `false` at the start. The
  /// holder of the turn writes it, and `HasWork()` reads it on core 0.
  std::atomic<bool> m_bUnsynced{false};
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_LOG_LOG_DEVICE_HPP_
