//
// logger.h
//
// Stands in for Circle's `CLogger` in the host tests of `tests/circle/`.
// Circle's heap allocator logs only when it runs out of memory and keeps a
// reserve for that message (`lib/heapallocator.cpp`). The heap test's heaps
// keep none (a reserve of `0` in `Setup()`), so a call there means the
// allocator did something the test does not expect, and is printed. The
// network code logs the faults of a connection and the calls that break its
// rules, and its messages are printed the same way. The logger keeps every
// message, so a test can check that a fault was reported and count the
// messages that hold a text among those the code logs besides.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TOOLS_PATCHES_LOGGER_H_
#define PRVSLY_TOOLS_PATCHES_LOGGER_H_

#include <algorithm>
#include <array>
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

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

/// @brief Circle's logger, printing to the host's standard error and counting
/// what it prints.
class CLogger {
 public:
  /// @brief The longest message the logger keeps, in bytes with its end; a
  /// longer one is kept cut short, and printed cut short.
  static constexpr std::size_t kMessageBytes = 512;

  /// @brief The one logger.
  /// @return The logger every caller shares, made at the first call, with no
  /// message yet.
  static CLogger *Get() {
    static CLogger logger;
    return &logger;
  }

  /// @brief Prints a message, as Circle's `Write()` logs one: @p source,
  /// `": "`, the message and a line end. Counts it and keeps it as the last.
  /// @param source Who logs it: the heap allocator's name, `"test"` in the
  /// test.
  /// @param severity How serious it is, any `TLogSeverity`; it changes
  /// nothing here.
  /// @param format The message, a `printf` format for the arguments after it.
  void Write(const char *source, TLogSeverity severity, const char *format, ...) {
    static_cast<void>(severity);
    std::array<char, kMessageBytes> message{};
    std::va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(message.data(), message.size(), format, arguments);
    va_end(arguments);
    std::fprintf(stderr, "%s: %s\n", source, message.data());
    m_Messages.emplace_back(message.data());
  }

  /// @brief Counts the messages written since the program started.
  /// @return The count, `0` or more.
  unsigned Written() const { return static_cast<unsigned>(m_Messages.size()); }

  /// @brief Reads the last message, without its source.
  /// @return The message, empty before the first one.
  const std::string &Last() const { return m_Messages.empty() ? kNoMessage : m_Messages.back(); }

  /// @brief Counts the messages written since the program started that
  /// contain a text, so a test finds its own among those the code logs besides.
  /// @param text The text to look for, such as the fixed part of a message's
  /// format.
  /// @return The count, `0` or more.
  unsigned Containing(std::string_view text) const {
    return static_cast<unsigned>(std::count_if(m_Messages.begin(), m_Messages.end(), [text](const std::string &message) {
      return message.find(text) != std::string::npos;
    }));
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
  /// What `Last()` returns before the first message: an empty text.
  static inline const std::string kNoMessage{};

  /// Every message written since the program started, without its source,
  /// in the order written; none by default.
  std::vector<std::string> m_Messages{};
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
