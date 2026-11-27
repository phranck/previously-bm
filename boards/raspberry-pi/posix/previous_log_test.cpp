//
// previous_log_test.cpp
//
// Tests where Previous's log lines go on the Pi
// (boards/raspberry-pi/posix/previous_log.cpp): off the spare core a line goes on
// to Previous's own Log_PrintfInt() as it was formatted, on the spare core it
// goes to the machine's log without its line end, and a line graver than the
// configured level allows goes nowhere. The test stands in for Previous's
// call, the spare core and the machine's log, and calls the wrapper itself,
// as the host's linker has no --wrap.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"

#include <configuration.h>
#include <log.h>

#include <array>
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <string>

using prvsly::test::Check;

namespace {

constexpr const char *kName = "Previous's log";

/// The room the stand-in for Previous's call formats into: `512` bytes, more than any line the wrapper passes on.
constexpr std::size_t kStandInBytes = 512;
/// A text longer than a line of Previous's log: `300` characters.
constexpr std::size_t kOverlongText = 300;
/// The most characters a line keeps: `255`, Previous's `256` bytes less the terminator.
constexpr std::size_t kLongestLine = 255;

int g_SpareCore = 0;             ///< What `prvsly_spare_core_current()` answers: `0` off the spare core, `1` on it.
int g_RealCalls = 0;             ///< How often Previous's own call was made.
std::string g_RealLine;          ///< The line Previous's own call was given, formatted.
LOGTYPE g_RealType = LOG_NONE;   ///< The type Previous's own call was given; `LOG_NONE` before any.
int g_MachineCalls = 0;          ///< How often the machine's log was written.
std::string g_MachineLine;       ///< The line the machine's log was given.

/** @brief Forgets every call, and puts the caller off the spare core. */
void Reset() {
  g_SpareCore = 0;
  g_RealCalls = 0;
  g_RealLine.clear();
  g_RealType = LOG_NONE;
  g_MachineCalls = 0;
  g_MachineLine.clear();
}

}  // namespace

/// Previous's settings, of which the wrapper reads the log level.
CNF_PARAMS ConfigureParams{};

extern "C" {

void __wrap_Log_PrintfInt(LOGTYPE type, const char *format, ...);  // NOLINT(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp,cert-dcl50-cpp): the call under test

/** @brief Stands in for Previous's own call: formats and keeps the line. */
void __real_Log_PrintfInt(LOGTYPE type, const char *format, ...) {  // NOLINT(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp,cert-dcl50-cpp): the name the wrapper calls
  std::array<char, kStandInBytes> line{};
  std::va_list arguments;
  va_start(arguments, format);
  static_cast<void>(std::vsnprintf(line.data(), line.size(), format, arguments));  // NOLINT(clang-diagnostic-format-nonliteral): the wrapper's format
  va_end(arguments);
  ++g_RealCalls;
  g_RealType = type;
  g_RealLine = line.data();
}

/** @brief Stands in for the host: whether the caller runs on the spare core. @return `g_SpareCore`. */
int prvsly_spare_core_current(void) { return g_SpareCore; }

/** @brief Stands in for the machine's log: keeps the line. @param message The line. */
void prvsly_log(const char *message) {
  ++g_MachineCalls;
  g_MachineLine = message;
}

}  // extern "C"

int main() {
  ConfigureParams.Log.nTextLogLevel = LOG_INFO;

  Reset();
  __wrap_Log_PrintfInt(LOG_WARN, "[ND] data path UNKNOWN read at %08X", 0x0F000123U);
  Check(g_RealCalls == 1 && g_RealType == LOG_WARN && g_RealLine == "[ND] data path UNKNOWN read at 0F000123" && g_MachineCalls == 0, kName,
        "off the spare core, a line goes on to Previous's own call, formatted, and not to the machine's log");

  Reset();
  g_SpareCore = 1;
  __wrap_Log_PrintfInt(LOG_WARN, "[ND] Memory controller UNKNOWN write at %08X\n", 0xFF800040U);
  Check(g_MachineCalls == 1 && g_MachineLine == "[ND] Memory controller UNKNOWN write at FF800040" && g_RealCalls == 0, kName,
        "on the spare core, it goes to the machine's log without its line end, and Previous's own call is not made");

  Reset();
  g_SpareCore = 1;
  const std::string overlong(kOverlongText, 'x');
  __wrap_Log_PrintfInt(LOG_ERROR, "%s", overlong.c_str());
  Check(g_MachineLine == std::string(kLongestLine, 'x'), kName, "a line longer than Previous's own is cut as Previous cuts it, at 255 characters");

  Reset();
  ConfigureParams.Log.nTextLogLevel = LOG_ERROR;
  __wrap_Log_PrintfInt(LOG_WARN, "[ND] dropped");
  g_SpareCore = 1;
  __wrap_Log_PrintfInt(LOG_WARN, "[ND] dropped");
  Check(g_RealCalls == 0 && g_MachineCalls == 0, kName, "a warning goes nowhere, on either core, where the level allows only errors");

  return prvsly::test::Finish();
}
