//
// log_queue_test.cpp
//
// Tests of core/log/log_queue.hpp: text comes out as it went in, also
// across the end of the ring, what does not fit is counted, and the count
// is reported once.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/log/log_queue.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <span>
#include <string_view>

namespace {

using prvsly::test::Check;

constexpr const char *kName = "log_queue";

/// A queue small enough to fill in a test.
constexpr std::size_t kSmall = 8;

/// Takes up to OUT's size from QUEUE and tells whether it was EXPECTED.
template <std::size_t Capacity, std::size_t Size>
bool TakesExactly(prvsly::LogQueue<Capacity> &queue, std::array<char, Size> &out, std::string_view expected) {
  const std::size_t count = queue.Take(out);
  return std::string_view(out.data(), count) == expected;
}

}  // namespace

int main() {
  {
    prvsly::LogQueue<kSmall> queue;
    std::array<char, kSmall> out{};
    Check(!queue.Pending(), kName, "an empty queue has nothing pending");
    Check(queue.Push(std::string_view("abc")) == 3, kName, "three bytes fit");
    Check(queue.Pending(), kName, "and are pending");
    Check(TakesExactly(queue, out, "abc"), kName, "and come out as they went in");
    Check(!queue.Pending(), kName, "after which nothing is pending");
  }
  {
    prvsly::LogQueue<kSmall> queue;
    std::array<char, 4> part{};
    std::array<char, kSmall> out{};
    static_cast<void>(queue.Push(std::string_view("abcdef")));
    Check(TakesExactly(queue, part, "abcd"), kName, "a take stops at the room it has");
    Check(queue.Push(std::string_view("ghijk")) == 5, kName, "freed room takes new text");
    Check(TakesExactly(queue, out, "efghijk"), kName, "which comes out in order across the ring's end");
  }
  {
    prvsly::LogQueue<4> queue;
    std::array<char, kSmall> out{};
    Check(queue.Push(std::string_view("abcdef")) == 4, kName, "a full queue takes what fits");
    Check(TakesExactly(queue, out, "abcd"), kName, "keeps the first bytes");
    Check(queue.Pending(), kName, "and has the drop pending once the text is out");
    Check(queue.TakeDropped() == 2, kName, "the two bytes dropped are counted");
    Check(queue.TakeDropped() == 0 && !queue.Pending(), kName, "and reported once");
  }
  {
    prvsly::LogQueue<4> queue;
    std::array<char, kSmall> out{};
    static_cast<void>(queue.Push(std::string_view("abcdef")));
    queue.Clear();
    Check(!queue.Pending() && queue.Take(out) == 0, kName, "Clear() forgets the text and the drops");
  }
  return prvsly::test::Finish();
}
