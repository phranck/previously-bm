/**
 * @file exit_test.cpp
 * @brief Tests the Pi's `exit()` (`exit.cpp`): it closes the C library's
 *        streams, logs its status and its caller as the kernel's panic, and
 *        halts, in that order.
 *
 * `exit.cpp` and the log line it writes (`boards/raspberry-pi/log/log.cpp`)
 * run with the stand-ins of `tests/circle/stubs/` for Circle's logger and of
 * `tests/circle/exit_stubs/` for `halt()`, and with `fcloseall()` named
 * `prvsly_test_fcloseall()` (`module.mk`). This file defines both functions.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"

#include <circle/logger.h>
#include <circle/startup.h>

#include <charconv>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

/**
 * @brief The Pi's `exit()`, which `--wrap=exit` sends every call of
 *        `exit()` to on the Pi (`exit.cpp`).
 * @param status What the caller ends with, any.
 */
extern "C" [[noreturn]] void __wrap_exit(int status);  // NOLINT(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp): the linker's --wrap names it

namespace {

using prvsly::test::Check;

/// The test's name, as each check's line gives it: `"exit"`.
constexpr const char *kName = "exit";
/// The status the test ends with: `3`, a status other than `0`, so the line
/// shows that it names the caller's.
constexpr int kStatus = 3;
/// What the log's line for `kStatus` begins with, the caller's address in
/// hexadecimal following it.
constexpr std::string_view kLineStart = "exit(3) called from 0x";
/// The source the line is logged under: `"prvsly"`, the kernel's
/// (`kKernelLogSource` in `boards/raspberry-pi/kernel/log_source.hpp`).
constexpr std::string_view kKernelSource = "prvsly";
/// The base of the caller's address in the line: `16`.
constexpr int kHexBase = 16;

/// What happened, one name a step, in order: `"close"` for the streams,
/// `"log"` for a line and `"halt"` for the halt; empty at the start.
std::vector<std::string> s_Steps{};
/// The source of the last line logged; empty before the first.
std::string s_Source{};
/// The severity of the last line logged; `LogTrace` before the first, which
/// `exit()` never logs with.
TLogSeverity s_Severity = LogTrace;
/// The text of the last line logged, without its source; empty before the
/// first.
std::string s_Message{};

/** @brief What `halt()` throws, so the test goes on after the halt. */
struct Halted {};

/**
 * @brief Takes a line from Circle's logger in the place of standard error
 *        (`CLogger::SetSink()`), and records it as a step.
 * @param source Who logs it.
 * @param severity How serious it is.
 * @param message The line, with its arguments put in.
 */
void Record(const char *source, TLogSeverity severity, const char *message) {
  s_Steps.emplace_back("log");
  s_Source = source;
  s_Severity = severity;
  s_Message = message;
}

/**
 * @brief The caller's address the line names, read as hexadecimal after
 *        `kLineStart`.
 * @param line The line `exit()` logged.
 * @return The address; `0` where the line does not begin with `kLineStart`
 *         or holds no hexadecimal number after it.
 */
std::uintptr_t CallerIn(std::string_view line) {
  if (!line.starts_with(kLineStart)) {
    return 0;
  }
  const std::string_view digits = line.substr(kLineStart.size());
  std::uintptr_t address = 0;
  const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), address, kHexBase);
  return error == std::errc{} && end == digits.data() + digits.size() ? address : 0;
}

/** @brief `exit()` closes the streams, logs the panic and halts, in that order. */
void TestExit() {
  CLogger::Get()->SetSink(Record);
  bool halted = false;
  try {
    __wrap_exit(kStatus);
  } catch (const Halted &) {
    halted = true;
  }
  CLogger::Get()->SetSink(nullptr);
  Check(halted, kName, "exit() ends in halt()");
  Check(s_Steps == std::vector<std::string>{"close", "log", "halt"}, kName,
        "it closes the C library's streams, then logs one line, then halts");
  Check(s_Severity == LogPanic && s_Source == kKernelSource, kName, "the line is a panic of the kernel's");
  Check(CallerIn(s_Message) != 0, kName, "the line names the status and the caller's address");
}

}  // namespace

extern "C" {

/**
 * @brief newlib's `fcloseall()` under the test build's name: records the
 *        close as a step.
 * @return `0`, as every stream closed.
 */
int prvsly_test_fcloseall(void) {
  s_Steps.emplace_back("close");
  return 0;
}

/** @brief Circle's `halt()`: records the halt as a step and throws `Halted`. */
void halt(void) {
  s_Steps.emplace_back("halt");
  throw Halted{};
}

}  // extern "C"

int main() {
  TestExit();
  return prvsly::test::Finish();
}
