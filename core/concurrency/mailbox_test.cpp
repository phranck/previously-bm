/**
 * @file mailbox_test.cpp
 * @brief Tests the box of one request at a time (`core/concurrency/mailbox.hpp`)
 *        on one thread: a post fills an empty box, a full box refuses the
 *        next post and keeps its letter, and a take empties it.
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/concurrency/mailbox.hpp"
#include "core/testing/check.hpp"

#include <optional>

namespace {

/// What the tests report as: `"mailbox"`.
constexpr const char *kName = "mailbox";

/** @brief A letter of two fields, so a mixed one shows. */
struct Letter {
  /// Its number, any value; `0` by default.
  unsigned number = 0;
  /// Its number's double, as each test writes it; `0` by default.
  unsigned twice = 0;
};

/// The first letter the tests post: number `7`.
constexpr Letter kFirst{.number = 7, .twice = 14};
/// The letter the full box refuses: number `9`.
constexpr Letter kRefused{.number = 9, .twice = 18};

/**
 * @brief Whether a letter taken is the one expected.
 * @param taken What `Take()` gave.
 * @param expected The letter posted.
 * @return `true` where a letter came out with both fields of @p expected.
 */
bool Is(const std::optional<Letter> &taken, const Letter &expected) {
  return taken.has_value() && taken->number == expected.number && taken->twice == expected.twice;
}

}  // namespace

/**
 * @brief Posts and takes on one thread and checks each step.
 * @return The check framework's result.
 */
int main() {
  prvsly::Mailbox<Letter> box;
  prvsly::test::Check(!box.Holds() && !box.Take().has_value(), kName, "a new box is empty and gives nothing");
  prvsly::test::Check(box.Post(kFirst) && box.Holds(), kName, "a post fills the empty box");
  prvsly::test::Check(!box.Post(kRefused), kName, "a full box refuses the next post");
  prvsly::test::Check(Is(box.Take(), kFirst), kName, "the take gives the first letter, not the refused one");
  prvsly::test::Check(!box.Holds() && !box.Take().has_value(), kName, "a take empties the box");
  prvsly::test::Check(box.Post(kRefused) && Is(box.Take(), kRefused), kName, "the emptied box takes the next post");
  return prvsly::test::Finish();
}
