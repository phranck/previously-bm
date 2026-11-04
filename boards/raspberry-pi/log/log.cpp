/**
 * @file log.cpp
 * @brief Writing a log line: see `log.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/log/log.hpp"

namespace prvsly {

namespace {

/// The format the logger gets: `"%s"`, so the whole line goes in as one
/// argument and the logger's formatting never reads the line itself as a
/// format, with a `'%'` in it written as it is.
constexpr const char *kAsIs = "%s";

}  // namespace

void LogText(const char *source, TLogSeverity severity, const char *text) {
  // Circle's logger takes printf-style arguments only; this is the one call
  // that passes any. WriteNoAlloc() would need none, but it leaves out the
  // time and the log event, and copies into 200 bytes with strcat().
  CLogger::Get()->Write(source, severity, kAsIs, text);  // NOLINT(cppcoreguidelines-pro-type-vararg): see above
}

LogLine::~LogLine() { LogText(m_pSource, m_Severity, m_Line.CString()); }

}  // namespace prvsly
