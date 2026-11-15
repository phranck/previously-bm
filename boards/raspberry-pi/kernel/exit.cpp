/**
 * @file exit.cpp
 * @brief The C library's `exit()` on the Pi, which ends the machine and runs
 *        no destructor.
 *
 * Previous ends on a fatal error with `exit()`, on the emulator's core.
 * newlib's `exit()` runs the static objects' destructors on the calling
 * core, the kernel's and the network's among them, while core 0 still runs
 * Circle's tasks, and its `_exit()` halts the calling core alone. So the
 * kernel is linked with `--wrap=exit` (`scripts/build/kernel.mk`), which
 * sends every call of `exit()` here. newlib's `exit()` is then not linked,
 * and nothing calls its `__call_exitprocs()`, which would run those
 * destructors: `scripts/gates/scheduler_callers.py` fails a kernel in which
 * anything does.
 *
 * Only the Pi builds this file: the desktop simulator ends as a process.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/kernel/log_source.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "core/text/text_line.hpp"

#include <circle/startup.h>

#include <stdio.h>  // fcloseall(), which <cstdio> does not declare

#include <bit>
#include <cstdint>

extern "C" {

/**
 * @brief `exit()`, which `--wrap=exit` sends here: closes the C library's
 *        streams, logs the status as a panic and halts every core.
 *
 * Closing a stream writes what it still holds to the card, as `exit()`
 * promises. The panic writes the log out (`Kernel::PanicHandler()`) and
 * halts every core (Circle's `CLogger::Write()`). No function registered
 * with `atexit()` runs, and no static object's destructor.
 *
 * @param status What the caller ends with, any. The log's line names it and
 *        the caller's return address: `"exit(1) called from 0x2A3F40"`.
 */
[[noreturn]] void __wrap_exit(int status) {  // NOLINT(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp): the linker's --wrap names it
  static_cast<void>(fcloseall());
  const auto caller = std::bit_cast<std::uintptr_t>(__builtin_return_address(0));
  {
    prvsly::LogLine(prvsly::kKernelLogSource, LogPanic)
        << "exit(" << status << ") called from 0x" << prvsly::Hex{.value = caller, .digits = 1};
  }
  // The panic's line halts every core, which its signature does not say.
  halt();
}

}  // extern "C"
