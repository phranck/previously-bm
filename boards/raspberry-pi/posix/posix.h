/**
 * @file posix.h
 * @brief What Previous's files need of the Pi's C library: `timegm()`
 *        declared, and `likely()`, `unlikely()` and `O_BINARY` defined once.
 *
 * newlib for Circle declares `access()`, `chmod()`, `chown()`, `getuid()`,
 * `execvp()`, `lutimes()` and `inet_ntoa()` but has none of them, and
 * neither declares nor has `timegm()`; `posix.cpp` defines all eight. The
 * board's build includes this header before each of Previous's files and
 * the port's (`scripts/build/kernel.mk`), since Previous's `timing.c` calls
 * `timegm()` without declaring it.
 *
 * Previous's `main.h` defines `likely()` and `unlikely()` with a parameter
 * `x`, and Circle's `<circle/macros.h>`, which Circle's `<assert.h>`
 * includes, with `exp`: two definitions that differ, and a warning in every
 * file that includes both. SLiRP's `slirp.h` defines `O_BINARY` as `0`,
 * newlib's `<fcntl.h>` as `_FBINARY`, and nothing that is built opens a
 * file with it. Both C library headers come first here, so their include
 * guards keep them from coming again, and the three are then defined as
 * Previous and SLiRP have them, which their own identical definitions leave
 * as they are (C11 6.10.3).
 *
 * This header is C, for Previous's C as much as the board's C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_POSIX_POSIX_H_
#define PRVSLY_BOARDS_RASPBERRY_PI_POSIX_POSIX_H_

#include <assert.h>
#include <fcntl.h>
#include <time.h>

#undef likely
#undef unlikely
#undef O_BINARY
/** The condition `x`, `0` for false and anything else for true, which the
 *  compiler is told is most likely true, so it lays the true branch out
 *  first; the result is the condition as `0` or `1` (Previous's `main.h`). */
#define likely(x)      __builtin_expect (!!(x), 1)
/** The condition `x`, which the compiler is told is most likely false; the
 *  result is the condition as `0` or `1` (Previous's `main.h`). */
#define unlikely(x)    __builtin_expect (!!(x), 0)
/** The flag for opening a file as binary: `0`, no flag, as every file on
 *  the card is binary (SLiRP's `slirp.h`). */
#define O_BINARY 0

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief The seconds since 1970 of a date and time in UTC, as other C
 *        libraries' `timegm()` has it.
 *
 * Previous's `timing.c` sets the NeXT's clock with it. Fields outside their
 * range count on into the next, as there; unlike there, @p time is left as
 * it is, which `timing.c` doesn't count on.
 *
 * @param time The date and time in UTC, any fields; `NULL` is refused.
 * @return The seconds, negative before 1970; `-1` with `errno` `EOVERFLOW`
 *         if the year lies beyond `-32767` to `32767`
 *         (`prvsly::UtcSeconds()`), or `EINVAL` if @p time is `NULL`.
 */
time_t timegm(struct tm *time);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_BOARDS_RASPBERRY_PI_POSIX_POSIX_H_ */
