/**
 * @file check.hpp
 * @brief The harness every host test reports through.
 *
 * Each check prints one line, `PASS` or `FAIL`, with the test's name and
 * what it checks, so a failure says which expectation broke without a
 * debugger. `Finish()` turns the count of failures into the test program's
 * exit status, which `scripts/build/host_tests.mk` stops on: the first
 * program that exits with `1` ends `make test`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_TESTING_CHECK_HPP_
#define PRVSLY_CORE_TESTING_CHECK_HPP_

#include <cstdio>

namespace prvsly::test {

/**
 * @brief The checks that failed so far in this test program.
 *
 * A function rather than a variable, so the header can be included by
 * every source of a test without a definition of its own anywhere.
 *
 * @return The count, from `0` at the program's start, which `Check()`
 *         raises by one for each failed check and `Finish()` reads.
 */
inline int &Failed() {
  static int failed = 0;
  return failed;
}

/**
 * @brief Prints whether an expectation holds, and counts it if not.
 * @param ok `true` if it holds, which prints `PASS`; `false` if not, which
 *        prints `FAIL` and counts it.
 * @param name The test it belongs to, such as `"text line"`.
 * @param what What it expects, in words a failure line can stand on.
 */
inline void Check(bool ok, const char *name, const char *what) {
  std::printf("%s  %s: %s\n", ok ? "PASS" : "FAIL", name, what);
  if (!ok) {
    Failed()++;
  }
}

/**
 * @brief Prints the summary of the test program.
 * @return `0` if every check held and `1` if any failed, for `main()` to
 *         return; with `1` the summary names how many failed.
 */
inline int Finish() {
  if (Failed() != 0) {
    std::printf("\n%d test(s) failed.\n", Failed());
    return 1;
  }
  std::printf("\nAll tests passed.\n");
  return 0;
}

}  // namespace prvsly::test

#endif  // PRVSLY_CORE_TESTING_CHECK_HPP_
