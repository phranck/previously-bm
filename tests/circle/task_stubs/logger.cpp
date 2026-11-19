//
// logger.cpp
//
// Defines the stand-in for Circle's `CLogger` that
// `tests/circle/task_stubs/circle/logger.h` declares, for the tests that
// build `lib/sched/task.cpp`. It is built with the test, which has the C
// library's headers, while `task.cpp` itself may be built without them.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/logger.h>

#include <cstdarg>
#include <cstdio>

CLogger *CLogger::Get() {
  static CLogger logger;
  return &logger;
}

void CLogger::Write([[maybe_unused]] const char *source, TLogSeverity severity, const char *format, ...) {
  std::va_list arguments;
  va_start(arguments, format);
  std::vsnprintf(m_Last, sizeof m_Last, format, arguments);
  va_end(arguments);
  if (severity == LogPanic) {
    ++m_nPanics;
  }
}
