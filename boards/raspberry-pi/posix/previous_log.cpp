/**
 * @file previous_log.cpp
 * @brief Previous's log on the Pi, safe to write from the NeXTdimension's
 *        core.
 *
 * Previous writes its log through `Log_PrintfInt()`
 * (`third_party/previous/src/debug/log.c`), which keeps the last line in a
 * static to count repeats and writes to the C library's `stderr`. Neither is
 * safe from two cores at once, and the i860's code writes a warning from the
 * spare core when the i860 touches a register Previous does not know
 * (`MC::read()` and `DP::lget()` in
 * `third_party/previous/src/dimension/nd_devs.cpp`). The Pi's kernel links
 * with `--wrap=Log_PrintfInt` (`scripts/build/kernel.mk`), so every call from
 * outside `log.c` comes here first. A line from the spare core goes to the
 * machine's log (`prvsly_log()`), whose logger takes a spin lock. Every other
 * line goes on to Previous's own `Log_PrintfInt()`, which writes it as it
 * always has.
 *
 * The desktop simulator does not build it: its linker has no `--wrap`, and
 * its i860 runs on the emulator's thread.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "host/log.h"
#include "host/spare_core.h"

#include <configuration.h>
#include <log.h>

#include <array>
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <cstring>

namespace {

/// The longest line a call writes, its terminator included: `256` bytes, as
/// Previous's own `Log_PrintfInt()` cuts its lines (`MAX_MSG_LEN` in
/// `third_party/previous/src/debug/log.c`, which keeps it to itself).
constexpr std::size_t kLineBytes = 256;

/// The line end some of Previous's formats carry, which a line of the
/// machine's log leaves out (`prvsly_log()`).
constexpr char kLineEnd = '\n';

}  // namespace

extern "C" {

/**
 * @brief Previous's own `Log_PrintfInt()`, under the name the linker's
 *        `--wrap` gives it.
 * @param type How grave the line is.
 * @param format The `printf()` format.
 */
void __real_Log_PrintfInt(LOGTYPE type, const char *format, ...);  // NOLINT(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp,cert-dcl50-cpp): the linker's --wrap names it, and it is Previous's printf-style call

/**
 * @brief Writes one of Previous's log lines where the core that writes it
 *        may; every caller of `Log_PrintfInt()` but `log.c` itself.
 * @param type How grave the line is; a line graver than
 *        `ConfigureParams.Log.nTextLogLevel` allows is dropped, as
 *        Previous's own call drops it. Only `LOG_FATAL`, `LOG_ERROR` and
 *        `LOG_WARN` lines reach this call, as Previous compiles the others
 *        out (`Log_Printf()` in `third_party/previous/src/debug/log.h`).
 * @param format The `printf()` format, with its arguments after it. The line
 *        is cut to `kLineBytes` with its terminator.
 */
void __wrap_Log_PrintfInt(LOGTYPE type, const char *format, ...);  // NOLINT(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp,cert-dcl50-cpp): the linker's --wrap names it, and it is Previous's printf-style call

void __wrap_Log_PrintfInt(LOGTYPE type, const char *format, ...) {  // NOLINT(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp,cert-dcl50-cpp): as above
  if (static_cast<int>(type) > ConfigureParams.Log.nTextLogLevel) {
    return;
  }
  std::array<char, kLineBytes> line{};
  // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,clang-diagnostic-format-nonliteral): the call stands in for Previous's printf-style one, whose format and arguments it formats
  std::va_list arguments;
  va_start(arguments, format);
  static_cast<void>(std::vsnprintf(line.data(), line.size(), format, arguments));
  va_end(arguments);
  // NOLINTEND(cppcoreguidelines-pro-type-vararg,clang-diagnostic-format-nonliteral)
  if (prvsly_spare_core_current() == 0) {
    __real_Log_PrintfInt(type, "%s", line.data());  // NOLINT(cppcoreguidelines-pro-type-vararg): Previous's call takes printf-style arguments
    return;
  }
  // The text, without the line end some formats carry.
  std::size_t end = std::strlen(line.data());
  while (end > 0 && line.at(end - 1) == kLineEnd) {
    --end;
  }
  line.at(end) = '\0';
  prvsly_log(line.data());
}

}  // extern "C"
