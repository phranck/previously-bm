//
// logger.h
//
// Stands in for Circle's `CLogger` in the host tests of `tests/circle/`.
// Circle's heap allocator logs only when it runs out of memory and keeps a
// reserve for that message (`lib/heapallocator.cpp`). The heap test's heaps
// keep none (a reserve of `0` in `Setup()`), so a call there means the
// allocator did something the test does not expect, and is printed. The
// network code logs the faults of a connection, and its messages are
// printed the same way. A test that has to see the messages takes them with
// a function of its own (`SetSink()`).
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TOOLS_PATCHES_LOGGER_H_
#define PRVSLY_TOOLS_PATCHES_LOGGER_H_

#include <cstdarg>
#include <cstddef>
#include <cstdio>

/// @brief How serious a log message is, as Circle names it, in Circle's
/// order and with Circle's values. The stand-in prints every message the
/// same way, whatever its severity.
enum TLogSeverity {
  /// `0`: the system stops, in Circle. The heap allocator writes its
  /// `"Out of memory"` with it when `STDLIB_SUPPORT` is below `3`; the test
  /// builds with `3` (`tests/circle/module.mk`).
  LogPanic,
  /// `1`: something failed. The network code writes these for a segment it
  /// can't send.
  LogError,
  /// `2`: something may go wrong. The heap allocator writes its
  /// `"Out of memory"` with it, through `WriteNoAlloc()`, when
  /// `STDLIB_SUPPORT` is `3`, as in the test.
  LogWarning,
  /// `3`: worth knowing. The heap allocator writes none.
  LogNotice,
  /// `4`: for debugging only. The heap allocator writes these only with
  /// `HEAP_DEBUG`, the network code only with `TCP_DEBUG`, which the tests
  /// leave undefined.
  LogDebug,
  /// `5`: to trace a component. Nothing the tests build writes one.
  LogTrace
};

/// @brief Circle's logger, printing to the host's standard error, or handing
/// its messages to a test.
class CLogger {
 public:
  /// @brief The one logger.
  /// @return The logger every caller shares, made at the first call.
  static CLogger *Get() {
    static CLogger logger;
    return &logger;
  }

  /// @brief What a test takes the messages with in the place of the host's
  /// standard error: who logs it, how serious it is, any `TLogSeverity`, and
  /// the message with its arguments put in, cut at `kSinkMessageLength`.
  using TSink = void (*)(const char *source, TLogSeverity severity, const char *message);

  /// @brief Hands every message from now on to a test, or prints them again.
  /// @param sink The test's function. It may throw, which stands for the halt
  /// a `LogPanic` message ends with on the board, and the exception leaves
  /// `Write()`. `nullptr`, as at the program's start, prints to standard
  /// error. The scheduler test counts the warnings and panics with one
  /// (`tests/circle/scheduler_secondary_core_test.cpp`).
  void SetSink(TSink sink) { m_Sink = sink; }

  /// @brief Prints a message, as Circle's `Write()` logs one: @p source,
  /// `": "`, the message and a line end. With a sink set (`SetSink()`), the
  /// sink gets the message and nothing is printed.
  /// @param source Who logs it: the heap allocator's name, `"test"` in the
  /// test.
  /// @param severity How serious it is, any `TLogSeverity`; it changes
  /// nothing here, and a sink is told it.
  /// @param format The message, a `printf` format for the arguments after it.
  void Write(const char *source, TLogSeverity severity, const char *format, ...) {
    char message[kSinkMessageLength] = {};
    std::va_list arguments;
    va_start(arguments, format);
    if (m_Sink == nullptr) {
      std::fprintf(stderr, "%s: ", source);
      std::vfprintf(stderr, format, arguments);
      std::fputc('\n', stderr);
    } else {
      static_cast<void>(std::vsnprintf(message, sizeof message, format, arguments));
    }
    va_end(arguments);
    if (m_Sink != nullptr) {
      m_Sink(source, severity, message);
    }
  }

  /// @brief Prints a message, as Circle's `WriteNoAlloc()` logs one without
  /// allocating memory; here the same as `Write()`.
  /// @param source Who logs it, as for `Write()`.
  /// @param severity How serious it is, any `TLogSeverity`; it changes
  /// nothing here.
  /// @param message The message, printed as it is.
  void WriteNoAlloc(const char *source, TLogSeverity severity, const char *message) {
    Write(source, severity, "%s", message);
  }

 private:
  /// The longest message a sink is given, with its end: `512` bytes. A longer
  /// one is cut there. Printing to standard error has no such limit.
  static constexpr std::size_t kSinkMessageLength = 512;
  /// Who takes the messages in the place of standard error; default
  /// `nullptr`, which prints them, set by `SetSink()`.
  TSink m_Sink = nullptr;
};

/// @brief Names the source of the messages a file logs with the macros
/// below, as Circle's `LOGMODULE` does: a constant `From` for the file.
/// @param name The source, such as `"netbuf"`.
#define LOGMODULE(name) static const char From[] = name

/// @brief Logs a message of severity `LogError` from `From`.
#define LOGERR(...) CLogger::Get()->Write(From, LogError, __VA_ARGS__)

/// @brief Logs a message of severity `LogWarning` from `From`.
#define LOGWARN(...) CLogger::Get()->Write(From, LogWarning, __VA_ARGS__)

/// @brief Logs a message of severity `LogDebug` from `From`.
#define LOGDBG(...) CLogger::Get()->Write(From, LogDebug, __VA_ARGS__)

#endif  // PRVSLY_TOOLS_PATCHES_LOGGER_H_
