/**
 * @file seqlock_test.cpp
 * @brief Tests a seqlock (`core/concurrency/seqlock.hpp`) on one thread: no
 *        record before the first publication, then always the latest, whole,
 *        whatever padding the record has.
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/concurrency/seqlock.hpp"
#include "core/testing/check.hpp"

#include <cstdint>
#include <optional>

namespace {

/// What the tests report as: `"seqlock"`.
constexpr const char *kName = "seqlock";

/** @brief A record with padding between its fields and a field that may be empty. */
struct Record {
  /// A byte, which padding follows; `0` by default.
  std::uint8_t kind = 0;
  /// A count; `0` by default.
  std::uint64_t count = 0;
  /// A value that may be missing; none by default.
  std::optional<std::uint32_t> value;

  /** @brief Whether two records hold the same fields. */
  bool operator==(const Record &) const = default;
};

/// The first record published.
constexpr Record kFirst{.kind = 3, .count = 0x0123456789ABCDEFU, .value = 42U};
/// The second, with no value.
constexpr Record kSecond{.kind = 7, .count = 9, .value = std::nullopt};

}  // namespace

/**
 * @brief Publishes and reads on one thread and checks each step.
 * @return The check framework's result.
 */
int main() {
  prvsly::Seqlock<Record> seqlock;
  prvsly::test::Check(!seqlock.Read(), kName, "nothing is read before the first publication");
  seqlock.Publish(kFirst);
  prvsly::test::Check(seqlock.Read() == kFirst && seqlock.Read() == kFirst, kName,
                      "a publication is read whole, and a read leaves it in place");
  seqlock.Publish(kSecond);
  prvsly::test::Check(seqlock.Read() == kSecond, kName, "the latest publication is the one read, an empty value included");
  return prvsly::test::Finish();
}
