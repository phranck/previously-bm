/**
 * @file log_rotation.hpp
 * @brief The log file kept within its limit: once it reaches the limit, what it holds becomes the older file and the log file starts anew, so the card holds at most two limits of log.
 *
 * A file is kept as the older file when a start finds it at the limit or
 * past it, and when the next write would take it past the limit. The older
 * file a start keeps holds the boots before it, the last of them at its end,
 * so the boot before a failed start is on the card beside the log of the
 * start after it. What the older file held before is removed.
 *
 * The Pi's log device (`boards/raspberry-pi/log/log_device.hpp`) writes the
 * log file through this, and keeps the file itself behind `LogFiles`, so
 * `log_rotation_test.cpp` runs the same decisions over files in memory.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_LOG_LOG_ROTATION_HPP_
#define PRVSLY_CORE_LOG_LOG_ROTATION_HPP_

#include <cstdint>
#include <optional>
#include <span>

namespace prvsly {

/** @brief The log file and its older file, as `LogRotation` asks them. */
class LogFiles {
public:
  LogFiles() = default;
  LogFiles(const LogFiles &) = delete;
  LogFiles &operator=(const LogFiles &) = delete;
  LogFiles(LogFiles &&) = delete;
  LogFiles &operator=(LogFiles &&) = delete;
  virtual ~LogFiles() = default;

  /**
   * @brief Opens the log file to write at its end, made if it is not there.
   * @return Its size in bytes; `std::nullopt` if it cannot be opened.
   */
  [[nodiscard]] virtual std::optional<std::uint32_t> OpenToAppend() = 0;

  /**
   * @brief Closes the log file and keeps it as the older file, in place of the older file there was.
   * @return `true` once the older file holds what the log file held and no log file is there; `false` if a step was refused.
   */
  [[nodiscard]] virtual bool KeepAsOlder() = 0;

  /**
   * @brief Opens the log file empty, made or emptied.
   * @return `true` once it is open; `false` otherwise.
   */
  [[nodiscard]] virtual bool StartAnew() = 0;

  /**
   * @brief Writes text at the log file's end.
   * @param text The text.
   * @return `true` once all of it is written; `false` otherwise.
   */
  [[nodiscard]] virtual bool Append(std::span<const char> text) = 0;
};

/** @brief The log file, kept within its limit. */
class LogRotation {
public:
  /**
   * @brief A log over its files.
   * @param files The files; they outlive this.
   * @param limit The most bytes the log file holds, more than any one `Write()`.
   */
  LogRotation(LogFiles &files, std::uint32_t limit) : m_pFiles(&files), m_Limit(limit) {}

  /**
   * @brief Opens the log file to append to it, as the Pi starts; one at the limit or past it is kept as the older file, and the log file starts anew.
   * @return `true` once it is open; `false` if it cannot be opened.
   */
  [[nodiscard]] bool Open();

  /**
   * @brief Writes text at the log file's end; a file it would take past the limit is kept as the older file first, and the text starts the log file anew.
   * @param text The text, fewer bytes than the limit, so a file never holds more than the limit.
   * @return `true` once it is written; `false` if a write was refused.
   */
  [[nodiscard]] bool Write(std::span<const char> text);

private:
  /**
   * @brief Keeps the log file as the older file and opens it anew, empty; if the older file cannot be kept, the log file is emptied all the same.
   * @return `true` once the empty log file is open; `false` otherwise.
   */
  [[nodiscard]] bool Rotate();

  LogFiles *m_pFiles;         ///< The files, from the constructor.
  std::uint32_t m_Limit;      ///< The most bytes the log file holds, from the constructor.
  std::uint32_t m_Size = 0;   ///< The bytes the log file holds now; `0` until `Open()`.
};

}  // namespace prvsly

#endif  // PRVSLY_CORE_LOG_LOG_ROTATION_HPP_
