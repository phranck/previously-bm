//
// span_at_test.cpp
//
// Tests of core/memory/span_at.hpp: an index inside the span reads and
// writes its element, and an index outside stops the program, which a
// child process shows. The child catches its own stop to write its
// coverage profile first, where the build has one (scripts/gates/
// coverage.py), since a process that stops writes none.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/memory/span_at.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <csignal>
#include <span>

#include <sys/wait.h>
#include <unistd.h>

#ifdef PRVSLY_COVERAGE
// The coverage runtime's, which writes the profile.
extern "C" int __llvm_profile_write_file();  // NOLINT(bugprone-reserved-identifier): the runtime's name
#endif

namespace {

/// The child's exit status when the index stopped it.
constexpr int kStopped = 42;
/// Its status when it went on.
constexpr int kWentOn = 43;

/**
 * @brief The child's handler for the stop: writes the coverage profile and exits.
 */
extern "C" void Stopped(int /*signal*/) {
#ifdef PRVSLY_COVERAGE
  (void)__llvm_profile_write_file();
#endif
  _exit(kStopped);
}

/**
 * @brief Whether an index past the end stops the program, in a child.
 * @return True if the child stopped there.
 */
bool StopsPastTheEnd() {
  const pid_t child = fork();
  if (child == 0) {
    (void)std::signal(SIGTRAP, Stopped);
    (void)std::signal(SIGILL, Stopped);
    std::array<int, 3> items{};
    (void)prvsly::At(std::span<int>{items}, items.size());
    _exit(kWentOn);
  }
  int status = 0;
  return child > 0 && waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == kStopped;
}

}  // namespace

int main() {
  constexpr const char *kName = "span at";
  std::array<int, 3> items = {10, 20, 30};
  const std::span<int> span{items};
  prvsly::test::Check(prvsly::At(span, 0) == 10 && prvsly::At(span, 2) == 30, kName, "reads the first and last");
  prvsly::At(span, 1) = 25;
  prvsly::test::Check(items.at(1) == 25, kName, "writes through to the element");
  const std::span<const int> fixed{items};
  prvsly::test::Check(prvsly::At(fixed, 1) == 25, kName, "reads a span of const elements");
  prvsly::test::Check(StopsPastTheEnd(), kName, "an index past the end stops the program");
  return prvsly::test::Finish();
}
