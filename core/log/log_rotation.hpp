/**
 * @file log_rotation.hpp
 * @brief The log file kept within its limit: once it reaches the limit, what it holds becomes the older file and the log file starts anew, so the card holds at most two limits of log while the card lets the older file be kept.
 *
 * A file is kept as the older file when a start finds it at the limit or
 * past it, and when the next write would take it past the limit. The older
 * file a start keeps holds the boots before it, the last of them at its end,
 * so the boot before a failed start is on the card beside the log of the
 * start after it. What the older file held before is removed.
 *
 * The card refuses to keep the older file while the log file or the older
 * file is open elsewhere, such as for a download (`FF_FS_LOCK` in
 * `scripts/build/circle_options.mk`). The log file then grows on past the
 * limit, and the card is asked again each time it has grown by a sixteenth of
 * the limit (`kRetriesPerLimit`). A log file that would grow past two limits
 * (`kMostLimitsWhileRefused`) starts anew, so each file holds two limits at
 * most and the card four.
 *
 * The Pi's log device (`boards/raspberry-pi/log/log_device.hpp`) writes the
 * log file through this, and keeps the file itself behind `LogFiles`, so
 * `log_rotation_test.cpp` runs the same decisions over files in memory.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_LOG_LOG_ROTATION_HPP_
#define PRVSLY_CORE_LOG_LOG_ROTATION_HPP_

#include <cstddef>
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
   * @return `true` once the older file holds what the log file held and no log file is there; `false` if a step was refused,
   *         and then the log file is still there, with what it held, though it may be closed.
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
   *
   * While the card refuses to keep the older file, the text goes at the end of the grown file instead, and the card is
   * asked again once the file has grown by a sixteenth of the limit; text that would take the file past
   * `kMostLimitsWhileRefused` limits starts it anew.
   *
   * @param text The text, fewer bytes than the limit, so a file the card lets go of never holds more than the limit.
   * @return `true` once it is written; `false` if a write was refused.
   */
  [[nodiscard]] bool Write(std::span<const char> text);

private:
  /// How many times the card is asked again to keep the older file while the log file grows by one limit with it
  /// refused: `16`, so once for each sixteenth of the limit. More asks more often, and each refusal the card logs adds a
  /// line.
  static constexpr std::uint32_t kRetriesPerLimit = 16;
  /// How many limits the log file grows to at most while the card refuses to keep the older file: `2`, past which it
  /// starts anew, so the card never fills with log.
  static constexpr std::uint32_t kMostLimitsWhileRefused = 2;

  /**
   * @brief Keeps the log file as the older file and opens it anew, empty. If the card refuses to keep it, the log file is
   *        opened to append again and grows on, unless `incoming` would take it past `kMostLimitsWhileRefused` limits or
   *        it cannot be opened; then it is emptied.
   * @param incoming The bytes about to be written, `0` as the Pi starts.
   * @return `true` once the log file is open; `false` otherwise.
   */
  [[nodiscard]] bool Rotate(std::size_t incoming);

  /**
   * @brief Opens the log file empty, and counts from `0` again up to the limit.
   * @return `true` once it is open; `false` otherwise.
   */
  [[nodiscard]] bool StartAnew();

  LogFiles *m_pFiles;         ///< The files, from the constructor.
  std::uint32_t m_Limit;      ///< The most bytes the log file holds, from the constructor.
  std::uint32_t m_Size = 0;   ///< The bytes the log file holds now; `0` until `Open()`.
  /// The size past which a write rotates the log file: `m_Limit`, from the constructor and after each start anew; while
  /// the card refuses to keep the older file, the grown size and a sixteenth of the limit, `kMostLimitsWhileRefused`
  /// limits at most.
  std::uint32_t m_RotateAt = m_Limit;
};

}  // namespace prvsly

#endif  // PRVSLY_CORE_LOG_LOG_ROTATION_HPP_
