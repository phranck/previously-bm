//
// logger.h
//
// Stands in for Circle's `CLogger` in the tests that build
// `lib/sched/task.cpp` with the stand-ins of `tests/circle/task_stubs/`. One
// of them builds it without the C++ standard library's headers
// (`-nostdinc++`), as Circle builds it by default, so this header includes
// nothing. The shared stand-in of `tests/circle/stubs/` keeps its messages in
// standard containers, so it cannot be read there. `task.cpp` logs a stack it
// cannot allocate with `LOGPANIC`, or with `LOGWARN` where `STDLIB_SUPPORT` is
// `3` or more, and the logger keeps the last message and
// counts the panics, so a test reads both. `tests/circle/task_stubs/logger.cpp`
// defines it.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TESTS_CIRCLE_TASK_STUBS_LOGGER_H_
#define PRVSLY_TESTS_CIRCLE_TASK_STUBS_LOGGER_H_

/// @brief How serious a log message is, as Circle names it, with Circle's values.
enum TLogSeverity {
  /// `0`: the system halts after the message, on the board; the logger counts it in `Panics()`.
  LogPanic,
  /// `1`: something failed.
  LogError,
  /// `2`: something may go wrong.
  LogWarning,
  /// `3`: worth knowing.
  LogNotice,
  /// `4`: for debugging only.
  LogDebug
};

/// @brief Circle's logger, as far as `task.cpp` calls it, keeping what a test reads.
class CLogger {
 public:
  /// @brief The longest message the logger keeps, in bytes with its end: `200`. A longer one is kept cut short.
  static constexpr unsigned kMessageBytes = 200;

  /// @brief The one logger.
  /// @return The logger every caller shares, with no message and no panic at the program's start.
  static CLogger *Get();

  /// @brief Keeps the message as the last, and counts it in `Panics()` where it is a panic. On the board a
  ///        panic halts the system; here the program goes on.
  /// @param source Who logs it, `"task"` for `task.cpp`, which the logger does not keep.
  /// @param severity How serious it is, any `TLogSeverity`.
  /// @param format The message, a `printf` format for the arguments after it.
  void Write(const char *source, TLogSeverity severity, const char *format, ...);

  /// @brief Counts the panics logged since the program started.
  /// @return The count, `0` or more.
  unsigned Panics() const { return m_nPanics; }

  /// @brief Reads the last message, without its source.
  /// @return The message, empty before the first one.
  const char *Last() const { return m_Last; }

 private:
  /// The panics logged since the program started, `0` at the start.
  unsigned m_nPanics = 0;
  /// The last message, empty at the start.
  char m_Last[kMessageBytes] = {};
};

/// @brief Names the source of a file's messages, as Circle's `LOGMODULE` does.
/// @param name The source, such as `"task"`.
#define LOGMODULE(name) static const char From[] = name

/// @brief Logs a message of severity `LogPanic` from `From`.
#define LOGPANIC(...) CLogger::Get()->Write(From, LogPanic, __VA_ARGS__)

/// @brief Logs a message of severity `LogWarning` from `From`. `task.cpp` logs a stack it cannot allocate with it,
///        before it throws `std::bad_alloc`, where `STDLIB_SUPPORT` is `3` or more.
#define LOGWARN(...) CLogger::Get()->Write(From, LogWarning, __VA_ARGS__)

#endif  // PRVSLY_TESTS_CIRCLE_TASK_STUBS_LOGGER_H_
