//
// input_test.cpp
//
// Tests of core/input: the union of what several USB keyboards hold and
// its changes (key_state), against values worked out by hand, and the queue
// that passes them on (key_change_queue) filled up with a key held.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/input/key_change_queue.hpp"
#include "core/input/key_state.hpp"
#include "core/testing/check.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace {

using prvsly::test::Check;

// USB HID usages of A and B, and left shift as a modifier bit and as a usage.
constexpr std::uint8_t kUsageA = 0x04;
constexpr std::uint8_t kUsageB = 0x05;
constexpr std::uint8_t kLeftShift = 0x02;
constexpr std::uint8_t kLeftShiftUsage = 0xE1;

void TestKeys() {
  const char *name = "keys";
  input::KeyState keys;
  std::vector<input::KeyChange> changes;
  const auto record = [&changes](const input::KeyChange &change) { changes.push_back(change); };

  keys.Report(0, {.modifiers = kLeftShift, .keys = {kUsageA}}, record);
  Check(changes.size() == 2 && changes.at(0).usage == kUsageA && changes.at(0).pressed &&
            changes.at(1).usage == kLeftShiftUsage && changes.at(1).pressed,
        name, "A and left shift pressed, in order of usage");
  Check(keys.Held().Down(kUsageA) && keys.Held().Modifiers() == kLeftShift, name, "held: A, modifiers 0x02");

  changes.clear();
  keys.Report(1, {.keys = {kUsageA, kUsageB}}, record);
  Check(changes.size() == 1 && changes.at(0).usage == kUsageB && changes.at(0).pressed, name,
        "a second keyboard holding A too: only B is new");

  changes.clear();
  keys.Report(0, {}, record);
  Check(changes.size() == 1 && changes.at(0).usage == kLeftShiftUsage && !changes.at(0).pressed &&
            keys.Held().Down(kUsageA),
        name, "the first lets go: shift up, A still held by the second");

  changes.clear();
  keys.Report(1, {.keys = {input::kRolloverError, input::kRolloverError}}, record);
  Check(changes.empty() && keys.Held().Down(kUsageB), name, "a rollover report changes nothing");

  changes.clear();
  keys.Remove(1, record);
  Check(changes.size() == 2 && !keys.Held().Down(kUsageA) && !keys.Held().Down(kUsageB), name,
        "a keyboard removed releases what it held");
  Check(!keys.Held().Down(1) && !keys.Held().Down(input::kUsageCount), name,
        "error codes and usages past 255 are never down");
}

/// The places of the queue `TestFullQueue` fills: `8`, so it holds `7`
/// changes, fewer than the keys typed into it.
constexpr std::size_t kTestQueuePlaces = 8;
/// The times the second keyboard presses and lets go of B while nothing
/// reads: `10`, so `20` changes, more than the queue holds.
constexpr unsigned kTypedKeys = 10;

/**
 * @brief A key held as its keyboard goes reaches the emulator let go, though
 *        another keyboard filled the queue while nothing read it.
 *
 * Without the places kept for releases (`input::KeyChangeQueue::Push`), the
 * queue fills with B and drops A's release, and the emulator holds A.
 */
void TestFullQueue() {
  const char *name = "full queue";
  input::KeyState keys;
  input::KeyChangeQueue<kTestQueuePlaces> queue;
  const auto push = [&queue](const input::KeyChange &change) { static_cast<void>(queue.Push(change)); };

  keys.Report(0, {.keys = {kUsageA}}, push);
  for (unsigned typed = 0; typed < kTypedKeys; ++typed) {
    keys.Report(1, {.keys = {kUsageB}}, push);
    keys.Report(1, {}, push);
  }
  keys.Remove(0, push);

  input::HeldKeys emulator;
  std::vector<input::KeyChange> taken;
  while (const std::optional<input::KeyChange> change = queue.Pop()) {
    emulator.Apply(*change);
    taken.push_back(*change);
  }
  Check(!taken.empty() && taken.front().usage == kUsageA && taken.front().pressed, name,
        "the first keyboard's A is passed on pressed");
  Check(!emulator.Down(kUsageA) && !emulator.Down(kUsageB), name,
        "its release reaches the emulator as the keyboard goes, though the second filled the queue meanwhile");
}

}  // namespace

int main() {
  TestKeys();
  TestFullQueue();
  return prvsly::test::Finish();
}
