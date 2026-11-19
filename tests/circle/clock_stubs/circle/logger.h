//
// logger.h
//
// Logger stand-in for Circle's clock tests: it keeps the last message, so a
// test can check what Circle reported.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_PATCHES_CLOCK_STUBS_LOGGER_H_
#define PRVSLY_PATCHES_CLOCK_STUBS_LOGGER_H_

#include <cstdarg>
#include <cstddef>
#include <cstdio>

enum TLogSeverity { LogPanic, LogError, LogWarning, LogNotice, LogDebug, LogTrace };

namespace circle_clock_test {
/// The bytes of `last_log`, its NUL included: `256`, more than any message of `timer.cpp` and `ntpclient.cpp` needs.
constexpr std::size_t kLastLogBytes = 256;
/// The last message `CLogger::Write()` was given, formatted and cut to `kLastLogBytes`; empty until the first one.
inline char last_log[kLastLogBytes] = {};
}  // namespace circle_clock_test

class CLogger {
 public:
  static CLogger *Get() {
    static CLogger logger;
    return &logger;
  }

  /// @brief Formats the message into `circle_clock_test::last_log`, as Circle's logger formats it for its device.
  /// @param source Unused.
  /// @param severity Unused.
  /// @param format The message, with `printf`'s conversions, which are the ones Circle's clock code uses.
  void Write([[maybe_unused]] const char *source, [[maybe_unused]] TLogSeverity severity, const char *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(circle_clock_test::last_log, sizeof circle_clock_test::last_log, format, arguments);
    va_end(arguments);
  }

  void WriteNoAlloc(const char *, TLogSeverity, const char *) {}
};

#define LOGMODULE(name) static const char From[] = name
#define LOGERR(...) CLogger::Get()->Write(From, LogError, __VA_ARGS__)
#define LOGWARN(...) CLogger::Get()->Write(From, LogWarning, __VA_ARGS__)
#define LOGDBG(...) CLogger::Get()->Write(From, LogDebug, __VA_ARGS__)

#endif  // PRVSLY_PATCHES_CLOCK_STUBS_LOGGER_H_
