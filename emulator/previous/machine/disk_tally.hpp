/**
 * @file disk_tally.hpp
 * @brief The NeXT's disk work added up since the machine started: the reads
 *        and writes of its disk images, and the waits Previous's SCSI model
 *        gives the NeXT for its disk.
 *
 * The front end tells the tally each `File_Read()` and `File_Write()` of
 * Previous's as it begins and ends (`host_file_read_begin()` to
 * `host_file_write_end()` in `emulator/previous/host/prefix.h`), and each wait
 * `SCSIdisk_Time()` models for a SCSI transfer (`host_scsi_time_modeled()`).
 * Each speed reading carries the totals (`SpeedReading::disk` in `state.hpp`),
 * so a test reads the exact work between any two readings by subtracting
 * them. Nothing resets a total while the machine runs. Only the emulator's
 * thread touches a tally.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_MACHINE_DISK_TALLY_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_MACHINE_DISK_TALLY_HPP_

#include <cstdint>

namespace prvsly::machine {

/**
 * @brief Seconds as whole microseconds, as the machine's time is given
 *        (`host_get_counter()` in `emulator/previous/host/host_calls.cpp`).
 * @param seconds The time, in seconds, any.
 * @return The microseconds, rounded down; `0` for `0` seconds and anything
 *         below.
 */
[[nodiscard]] std::uint64_t MicrosecondsOf(double seconds);

/** @brief Which way a file access of Previous's goes. */
enum class FileAccess : std::uint8_t {
  /// A `File_Read()`: `0`, the default.
  Read,
  /// A `File_Write()`: `1`.
  Write,
};

/**
 * @brief A file access as it begins: its way, its bytes and its time, named
 *        apart so a caller cannot give one for another.
 */
struct FileAccessBegun {
  /// Which way it goes; `FileAccess::Read` by default.
  FileAccess access = FileAccess::Read;
  /// The bytes it is asked for, any; `0` by default.
  std::uint32_t bytes = 0;
  /// When it began, in seconds (`prvsly_time()`); `0` by default.
  double began = 0.0;
};

/**
 * @brief The disk work since the machine started, as one speed reading
 *        carries it.
 *
 * A read or write counts once it has ended, whether it succeeded or failed,
 * with the bytes it was asked for. Its time is the host's, from its begin to
 * its end, and together the two times are what the speed report's `disk`
 * share counts (`PRVSLY_PROFILE_DISK` in `emulator/previous/profile/profile.h`).
 * The SCSI waits are the NeXT's time, which the NeXT spends waiting while its
 * CPU runs on.
 */
struct DiskTotals {
  /// The `File_Read()` calls that have ended; `0` by default.
  std::uint64_t file_reads = 0;
  /// The bytes they were asked to read; `0` by default.
  std::uint64_t file_read_bytes = 0;
  /// The host's time inside them, in microseconds; `0` by default.
  std::uint64_t file_read_microseconds = 0;
  /// The `File_Write()` calls that have ended, each a write and a flush;
  /// `0` by default.
  std::uint64_t file_writes = 0;
  /// The bytes they were asked to write; `0` by default.
  std::uint64_t file_write_bytes = 0;
  /// The host's time inside them, in microseconds; `0` by default.
  std::uint64_t file_write_microseconds = 0;
  /// The SCSI transfers Previous's model gave a wait for
  /// (`host_scsi_time_modeled()`); `0` by default.
  std::uint64_t scsi_transfers = 0;
  /// The waits it gave them together, in microseconds of the NeXT's time:
  /// in cycle time the NeXT waits for each as long, in variable time
  /// (`bRealtime`) Previous waits `100` µs instead (`CycInt_AddTimeEvent()`
  /// in Previous's `cycInt.c`); `0` by default.
  std::uint64_t scsi_modeled_microseconds = 0;
};

/**
 * @brief Adds up the NeXT's disk work, on the emulator's thread.
 *
 * Previous's file accesses never overlap, so one begin is open at a time.
 */
class DiskTally {
public:
  /**
   * @brief A file access begins.
   * @param begun Its way, its bytes and when it began.
   */
  void FileBegins(const FileAccessBegun &begun);

  /**
   * @brief The access `FileBegins()` began has ended, and counts.
   * @param now The time, in seconds, from the begin's on.
   * @return The seconds it took, which the front end adds to the speed
   *         report's `disk` share; `0` where @p now lies before the begin.
   */
  double FileEnds(double now);

  /**
   * @brief Counts one SCSI transfer's wait as Previous's model gave it.
   * @param microseconds The wait, in microseconds of the NeXT's time, at
   *        least `100` from `SCSIdisk_Time()`; one below `0` adds `0`.
   */
  void ScsiTimeModeled(std::int64_t microseconds);

  /**
   * @brief The totals now.
   * @return Every count and byte as added up, each time rounded down to
   *         microseconds (`MicrosecondsOf()`) from its sum in seconds, so a
   *         rounding never adds up.
   */
  [[nodiscard]] DiskTotals Totals() const;

private:
  /// The open access, as `FileBegins()` was given it; a read of `0` bytes
  /// at `0` seconds at the start.
  FileAccessBegun m_Open{};
  /// The reads that have ended; `0` at the start.
  std::uint64_t m_Reads = 0;
  /// Their bytes; `0` at the start.
  std::uint64_t m_ReadBytes = 0;
  /// Their time, in seconds; `0` at the start.
  double m_ReadSeconds = 0.0;
  /// The writes that have ended; `0` at the start.
  std::uint64_t m_Writes = 0;
  /// Their bytes; `0` at the start.
  std::uint64_t m_WriteBytes = 0;
  /// Their time, in seconds; `0` at the start.
  double m_WriteSeconds = 0.0;
  /// The SCSI transfers counted; `0` at the start.
  std::uint64_t m_ScsiTransfers = 0;
  /// Their modeled waits, in microseconds; `0` at the start.
  std::uint64_t m_ScsiMicroseconds = 0;
};

}  // namespace prvsly::machine

#endif  // PRVSLY_EMULATOR_PREVIOUS_MACHINE_DISK_TALLY_HPP_
