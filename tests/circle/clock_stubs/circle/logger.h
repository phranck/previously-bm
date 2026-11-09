//
// logger.h
//
// Logger stand-in for Circle's clock tests.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_PATCHES_CLOCK_STUBS_LOGGER_H_
#define PRVSLY_PATCHES_CLOCK_STUBS_LOGGER_H_

#include <cstdarg>

enum TLogSeverity { LogPanic, LogError, LogWarning, LogNotice, LogDebug, LogTrace };

class CLogger {
 public:
  static CLogger *Get() {
    static CLogger logger;
    return &logger;
  }

  void Write(const char *, TLogSeverity, const char *, ...) {}
  void WriteNoAlloc(const char *, TLogSeverity, const char *) {}
};

#define LOGMODULE(name) static const char From[] = name
#define LOGERR(...) CLogger::Get()->Write(From, LogError, __VA_ARGS__)
#define LOGWARN(...) CLogger::Get()->Write(From, LogWarning, __VA_ARGS__)
#define LOGDBG(...) CLogger::Get()->Write(From, LogDebug, __VA_ARGS__)

#endif  // PRVSLY_PATCHES_CLOCK_STUBS_LOGGER_H_
