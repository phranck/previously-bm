//
// startup.h
//
// Stands in for Circle's `<circle/startup.h>` in the host test of the Pi's
// `exit()` (`boards/raspberry-pi/kernel/exit_test.cpp`), which defines both
// functions below. `halt()` is declared as Circle declares it. The test build
// also names newlib's `fcloseall()`, which macOS's C library does not have,
// `prvsly_test_fcloseall()` (`boards/raspberry-pi/kernel/module.mk`), so it is
// declared here, where `exit.cpp` reads it before its call.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TESTS_CIRCLE_EXIT_STUBS_STARTUP_H_
#define PRVSLY_TESTS_CIRCLE_EXIT_STUBS_STARTUP_H_

extern "C" {

/// @brief Halts every core, as Circle's `halt()` does on the Pi. The test's
/// records the halt and throws, so the test goes on after it, as nothing the
/// caller does may follow a halt.
[[noreturn]] void halt(void);

/// @brief newlib's `fcloseall()` under the name the test build gives it:
/// closes every stream of the C library. The test's counts the call and
/// returns `0`, as newlib's does once every stream is closed.
/// @return `0` where every stream closed, `EOF` where one did not.
int prvsly_test_fcloseall(void);

}  // extern "C"

#endif  // PRVSLY_TESTS_CIRCLE_EXIT_STUBS_STARTUP_H_
