/**
 * @file assertion_failed.cpp
 * @brief What Circle's `assert()` calls in the host tests of `tests/circle/`.
 *
 * Circle's `include/assert.h` turns a false `assert()` into a call of
 * `assertion_failed()`, which Circle's kernel defines and the host does not.
 * Every Circle test program links this one (`tests/circle/module.mk`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include <cstdio>
#include <cstdlib>

/**
 * @brief Reports an assertion of Circle's code that does not hold and stops
 *        the test program, which `make test` then reports as failed.
 * @param pExpr The expression that was false.
 * @param pFile The file it is in.
 * @param nLine Its line.
 */
extern "C" [[noreturn]] void assertion_failed(const char *pExpr, const char *pFile, unsigned nLine) {
  static_cast<void>(std::fprintf(stderr, "assertion failed: %s (%s:%u)\n", pExpr, pFile, nLine));
  std::abort();
}
