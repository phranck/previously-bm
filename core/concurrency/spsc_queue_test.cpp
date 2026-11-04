//
// spsc_queue_test.cpp
//
// Tests of core/concurrency/spsc_queue.hpp on one thread: it holds one
// fewer than its places, first in first out, a freed place is used again,
// PushAll() adds all of its items or none, and Held(), Peek() and Drop() say
// what it holds, copy the oldest out and take them. spsc_queue_threads_test.cpp
// runs it across two threads.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/concurrency/spsc_queue.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstdint>
#include <optional>

namespace {

using prvsly::test::Check;

constexpr const char *kName = "queue";

/** @brief A queued item: a key and whether it went down, as the keyboards queue them. */
struct KeyChange {
  std::uint8_t usage;  ///< The key's USB HID usage.
  bool pressed;        ///< Down, or up.
};

// USB HID usages of A and B.
constexpr std::uint8_t kUsageA = 0x04;
constexpr std::uint8_t kUsageB = 0x05;
// Usages that show where a key went, past those above.
constexpr std::uint8_t kDropped = 0x10;
constexpr std::uint8_t kReused = 0x11;
// A queue of four places holds three.
constexpr std::size_t kPlaces = 4;
constexpr std::uint8_t kHeld = kPlaces - 1;
/// The samples queue's places in `TestPeekAndDrop()`: `8`, so it holds `7`.
constexpr std::size_t kSamplePlaces = 8;

/**
 * @brief How much a queue holds, the oldest items copied out without taking them, and the oldest dropped once they
 *        are used, across the queue's end: what the sound's job does with the emulator's samples.
 */
void TestPeekAndDrop() {
  input::SpscQueue<std::int16_t, kSamplePlaces> samples;
  const std::array<std::int16_t, 5> first = {1, 2, 3, 4, 5};
  Check(samples.Held() == 0 && samples.PushAll(first) && samples.Held() == first.size(), kName,
        "it holds nothing at first, then what was pushed");
  std::array<std::int16_t, 3> look{};
  Check(samples.Peek(look) == look.size() && look == std::array<std::int16_t, 3>{1, 2, 3} &&
            samples.Held() == first.size(),
        kName, "a look copies the oldest out and leaves them in");
  samples.Drop(look.size());
  // The next five wrap around the end of the eight places.
  const std::array<std::int16_t, 5> second = {6, 7, 8, 9, 10};
  constexpr std::size_t kSamplesHeld = kSamplePlaces - 1;
  Check(samples.Held() == first.size() - look.size() && samples.PushAll(second) && samples.Held() == kSamplesHeld,
        kName, "a drop frees what was looked at, and the places are used again");
  std::array<std::int16_t, kSamplePlaces> all{};
  Check(samples.Peek(all) == kSamplesHeld && all.at(0) == first.at(look.size()) &&
            all.at(kSamplesHeld - 1) == second.back(),
        kName, "a look larger than what is held copies all of it, in order, across the end");
  samples.Drop(all.size());
  Check(samples.Held() == 0 && !samples.Pop(), kName, "a drop of more than is held empties it");
}

}  // namespace

int main() {
  input::SpscQueue<KeyChange, kPlaces> queue;
  Check(!queue.Pop(), kName, "empty at first");
  bool all = true;
  for (std::uint8_t usage = kUsageA; usage < kUsageA + kHeld; usage++) {
    all = all && queue.Push({.usage = usage, .pressed = true});
  }
  Check(all && !queue.Push({.usage = kDropped, .pressed = true}), kName, "holds one fewer than its places, then drops");
  const std::optional<KeyChange> first = queue.Pop();
  Check(first && first->usage == kUsageA, kName, "first in, first out");
  Check(queue.Push({.usage = kReused, .pressed = false}), kName, "a place freed is used again");
  unsigned left = 0;
  while (queue.Pop()) {
    left++;
  }
  Check(left == kHeld, kName, "the rest comes out, then nothing");

  const std::array<KeyChange, 2> tap = {KeyChange{.usage = kUsageA, .pressed = true},
                                        KeyChange{.usage = kUsageA, .pressed = false}};
  Check(queue.PushAll(tap) && queue.Push({.usage = kUsageB, .pressed = true}), kName, "two at once, and one more");
  Check(!queue.PushAll(tap), kName, "two where one place is left: none");
  const std::optional<KeyChange> press = queue.Pop();
  const std::optional<KeyChange> release = queue.Pop();
  const std::optional<KeyChange> after = queue.Pop();
  Check(press && press->pressed && release && !release->pressed && after && after->usage == kUsageB && !queue.Pop(),
        kName, "the two in order, then the one, and nothing of the two that didn't fit");
  TestPeekAndDrop();
  return prvsly::test::Finish();
}
