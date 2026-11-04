/**
 * @file log.hpp
 * @brief A log line written with `TextLine`'s typed parts.
 *
 * Handed to Circle's logger in one piece when it goes out of scope:
 *
 * @code
 * prvsly::LogLine(kFrom, LogNotice) << "HDMI" << port << ", " << width;
 * @endcode
 *
 * Circle's logger writes the line with the time, the source and `": "`
 * before it to the log device (`log_device.hpp`), and drops a line less
 * severe than the `loglevel` option in `cmdline.txt` allows.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_LOG_LOG_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_LOG_LOG_HPP_

#include "core/text/text_line.hpp"

#include <circle/logger.h>

#include <string_view>
#include <type_traits>

namespace prvsly {

/**
 * @brief Writes a text to Circle's log as it is, however long.
 *
 * `prvsly_log()` writes the emulator's lines this way, and every `LogLine`
 * when it goes out of scope.
 *
 * @param source The module's name, as Circle's logger shows it before the
 *        line: each part of the kernel has its own `kLogSource`, as
 *        `"input"` or `"prvsly"`.
 * @param severity How severe it is: `LogPanic`, which halts the Pi after the
 *        line, `LogError`, `LogWarning`, `LogNotice` or `LogDebug`.
 * @param text The text, with its NUL, any length; a `'%'` in it is written
 *        as it is.
 */
void LogText(const char *source, TLogSeverity severity, const char *text);

/** @brief One line of Circle's log, written when it goes out of scope. */
class LogLine {
public:
  /**
   * @brief A line to be logged.
   * @param source The module's name, as `LogText()` takes it.
   * @param severity How severe it is, as `LogText()` takes it.
   */
  LogLine(const char *source, TLogSeverity severity) : m_pSource(source), m_Severity(severity) {}

  /** @brief Writes the line to Circle's log (`LogText()`). */
  ~LogLine();

  LogLine(const LogLine &) = delete;
  LogLine &operator=(const LogLine &) = delete;
  LogLine(LogLine &&) = delete;
  LogLine &operator=(LogLine &&) = delete;

  /**
   * @brief Appends a part, as `TextLine` writes it; a line is cut at
   *        `TextLine::kLengthMax`, `255` characters.
   *
   * Not for an array: a string literal takes the overload for text, so it
   * reaches `TextLine` as a `std::string_view` rather than as a pointer it
   * would decay into here (C++ Core Guidelines, Bounds.3).
   *
   * @param part The part: a number, a character, or any type `TextLine`
   *        writes.
   * @return This line.
   */
  template <typename Part>
    requires(!std::is_array_v<Part>)
  LogLine &operator<<(const Part &part) {
    m_Line << part;
    return *this;
  }

  /**
   * @brief Appends text.
   * @param text The text, any; cut where the line's room ends.
   * @return This line.
   */
  LogLine &operator<<(std::string_view text) {
    m_Line << text;
    return *this;
  }

private:
  const char *m_pSource;         ///< The module's name, from the constructor.
  TLogSeverity m_Severity;       ///< How severe the line is, from the constructor.
  TextLine m_Line;               ///< The text; empty at the start.
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_LOG_LOG_HPP_
