/**
 * @file yescrypt_steps.h
 * @brief What Openwall's yescrypt tells the check that runs it.
 *
 * `patches/yescrypt/steps_hook.diff` has the two loops of `yescrypt-opt.c`
 * that take a check's time call `prvsly_yescrypt_two_steps()`, and
 * `yescrypt.cpp` defines it. This header is C, for yescrypt's C as much as
 * the check's C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_CRYPTO_YESCRYPT_STEPS_H_
#define PRVSLY_INTERFACE_ADMIN_CRYPTO_YESCRYPT_STEPS_H_

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Counts two steps of yescrypt's memory-hard loops, and hands the
 *        processor back once enough have passed.
 *
 * `smix1()` and `smix2()` of `yescrypt-opt.c` call it once in each round of
 * the loop a setting without a ROM runs, and a round mixes two blocks, which
 * are the steps scrypt counts. Every `kScryptYieldEvery` steps it calls the
 * yield of the check that runs (`YescryptMatches()` in `yescrypt.hpp`), on
 * the thread that runs the check.
 */
void prvsly_yescrypt_two_steps(void);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_INTERFACE_ADMIN_CRYPTO_YESCRYPT_STEPS_H_ */
