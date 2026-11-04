/**
 * @file log_device.hpp
 * @brief Where Circle's log and stdio go: the serial port, the serial port
 *        and the log file on the SD card, or nowhere.
 *
 * Text comes in on any core and from interrupts (`Write()`). For the file it
 * is queued (`log_queue.hpp`) and written out by `Drain()`, which core 1
 * calls once a frame (`HostAv::Present()`) and while it waits
 * (`prvsly_sleep_us()`), and by `Flush()`, which core 0 calls during start
 * up, before core 1 runs the emulator, and the panic handler calls before
 * the Pi halts. Once the emulator runs, core 0 leaves the file to core 1
 * (`prvsly::Kernel::ReportCore1()`). Whoever writes the file holds its turn
 * (`turn.hpp`): a drain or flush that finds the other core writing skips
 * rather than waits, and no part of the file's state is touched by two
 * cores at once. FatFs locks the card's volume on its own
 * (`FF_FS_REENTRANT`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_LOG_LOG_DEVICE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_LOG_LOG_DEVICE_HPP_

#include "core/log/log_queue.hpp"
#include "core/log/log_rotation.hpp"

#include "boards/raspberry-pi/circle/clock.hpp"
#include "boards/raspberry-pi/storage/card.hpp"
#include "host/log.h"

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
 *        (`boards/raspberry-pi/picture/video_output.cpp`).
 */
void FlushStartupLog();

namespace prvsly {

/// The log file on the SD card: `"/previously.log"`, in the card's root.
/// The log goes there with `enable_logging=file` (`PRVSLY_LOG_FILE`), and
/// `tests/pi/testloop.py` reads it as `LOG_PATH`. A file that can't be
/// opened is reported on the serial port as `"Cannot open "` and this path.
inline constexpr const char *kLogFilePath = "/previously.log";

/// The log file's older file: `"/previously.log.old"`, beside it. Once the
/// log file reaches `kLogFileLimitBytes`, what it holds moves here, in place
/// of what this held, and the log file starts anew (`LogRotation`).
inline constexpr const char *kOlderLogFilePath = "/previously.log.old";

/// The most the log file holds: `1048576` bytes, 1 MiB, so the card holds at
/// most twice that of log, with the older file. A start that finds the file
/// at the limit or past it, and a write that would take it past, keep it as
/// the older file first.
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
   * @param destination `PRVSLY_LOG_OFF`, `0`, drops every line;
   *        `PRVSLY_LOG_UART`, `1`, sends them to the serial port;
   *        `PRVSLY_LOG_FILE`, `2`, to the serial port and the file. Any other
   *        value, and the one the log already has, changes nothing.
   * @return `true` once the log goes there, also when it already did;
   *         `false` for any other value, and `false`, with the log off, if
   *         the file cannot be opened.
   */
  bool SetDestination(int destination);

  /**
   * @brief Where the log goes; any core.
   * @return `PRVSLY_LOG_OFF`, `PRVSLY_LOG_UART` or `PRVSLY_LOG_FILE`;
   *         `PRVSLY_LOG_UART` until the kernel sets it, and `PRVSLY_LOG_OFF`
   *         once the file failed.
   */
  [[nodiscard]] int GetDestination() const { return m_Destination.load(std::memory_order_acquire); }

  /**
   * @brief Writes text to the serial port, and queues it for the file;
   *        any core, also from interrupts.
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
   *        or syncs it once the queue is empty, unless the other core is
   *        writing the file. Does nothing while no file is open.
   */
  void Drain();

  /**
   * @brief Writes everything queued to the file and syncs it, unless the
   *        other core is writing the file.
   *
   * The kernel calls it between the steps of its start, its panic handler
   * calls it before the cores halt, and `FlushStartupLog()` during the
   * display's start.
   */
  void Flush();

  /**
   * @brief Writes everything queued and closes the file, before a reboot
   *        or power off; waits for the file's turn. The serial port goes on
   *        taking the log.
   */
  void Close();

private:
  /// The queue between the cores: `32768` bytes. Text beyond what it holds
  /// is dropped and counted, and the file says `"["` with the bytes and
  /// `" bytes of log lost]"` once the queue has been written out. A larger
  /// queue loses less while the file can't keep up.
  static constexpr std::size_t kQueueBytes = 32768;
  /// What one `Drain()` writes at most: `1024` bytes, so a frame spends
  /// little time on the log. `Flush()` and `Close()` write piece after piece
  /// of this size until the queue is empty.
  static constexpr std::size_t kPieceBytes = 1024;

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
   *        take past `kLogFileLimitBytes` as the older file first; syncs the file if the last sync was 3 s ago or more
   *        (`kSyncWhileWriting`). A write or sync that fails turns the log
   *        off (`Fail()`). Needs the file's turn.
   */
  void WritePiece();

  /**
   * @brief Syncs the file once nothing has been written for 500 ms
   *        (`kSyncWhenIdle`) since the last sync. Needs the file's turn.
   */
  void SyncWhenIdle();

  /**
   * @brief Writes a line saying how much of the log was lost:
   *        `"[N bytes of log lost]"`. Needs the file's turn.
   * @param dropped The bytes lost, more than `0`.
   * @return `true` if it was written, `false` if the card refused.
   */
  bool WriteDroppedNote(std::size_t dropped);

  /**
   * @brief Turns the log off after the file failed, and closes it; the
   *        serial port then gets nothing either. Needs the file's turn.
   */
  void Fail();

  /**
   * @brief Whether the queue holds text or a drop to report.
   * @return `true` if so, `false` if it is empty and nothing was lost.
   */
  bool QueuePending();

  /// The serial port; every line goes there with `PRVSLY_LOG_UART` and
  /// `PRVSLY_LOG_FILE`.
  CDevice *m_pSerial;
  /// Where the log goes: `PRVSLY_LOG_OFF`, `PRVSLY_LOG_UART`, the start, or
  /// `PRVSLY_LOG_FILE`.
  std::atomic<int> m_Destination{PRVSLY_LOG_UART};
  /// Guards `m_Queue`, from interrupts too.
  CSpinLock m_QueueLock;
  /// Text for the file, up to `kQueueBytes`; empty at the start.
  LogQueue<kQueueBytes> m_Queue;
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
  /// When the file was last synced, or opened; `0` at the start.
  ClockTicks m_LastSync{};
  /// Whether the file was written to since then; `false` at the start.
  bool m_bUnsynced = false;
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_LOG_LOG_DEVICE_HPP_
