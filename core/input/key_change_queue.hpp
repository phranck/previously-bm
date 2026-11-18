/**
 * @file key_change_queue.hpp
 * @brief The key changes from one core to another, with a place kept for the
 *        release of every key passed on pressed.
 *
 * The USB interrupt on core 0 queues the keyboards' changes and the emulator
 * on core 1 takes them (`SpscQueue`). While the emulator doesn't read, the
 * queue fills. If it took changes until it was full, the release of a key it
 * had passed on pressed would find no place, and the emulator would hold
 * that key for good: a key let go, or held as its keyboard is unplugged. So
 * a press is dropped once the places left would no longer hold a release for
 * each key passed on pressed, and such a release always finds its place. A
 * key whose press was dropped has its release dropped too, since the
 * emulator never saw it go down.
 *
 * Pure, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_INPUT_KEY_CHANGE_QUEUE_HPP_
#define PRVSLY_CORE_INPUT_KEY_CHANGE_QUEUE_HPP_

#include "core/concurrency/spsc_queue.hpp"
#include "core/input/held_keys.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>

namespace input {

/**
 * @brief A queue of key changes between one writer and one reader that never
 *        drops the release of a key it passed on pressed.
 *
 * The Pi's USB keyboards keep one (`Keyboards` in
 * `boards/raspberry-pi/input/keyboards.hpp`, sized by its `kKeyQueuePlaces`),
 * and the emulator takes from it only as many changes as its own queue has
 * a place for (`prvsly::KeyQueue::Fill` in
 * `emulator/previous/input/key_queue.hpp`), so what waits here is not lost
 * there either.
 *
 * @tparam Places Its places, `2` or more. It holds `Places - 1` changes, as
 *         `SpscQueue` does.
 */
template <std::size_t Places>
class KeyChangeQueue {
public:
  /**
   * @brief Queues a key change; the writer only.
   *
   * A press goes in while the places left after it still hold a release for
   * every key passed on pressed, its own key included. A release goes in if
   * its key's last press went in, and then always finds a place.
   *
   * @param change The change, any usage from `0` to `255`.
   * @return `true` once it is queued; `false` if it is dropped: a press with
   *         no place beyond those kept for releases, or a release whose press
   *         was dropped.
   */
  bool Push(const KeyChange &change) {
    bool &passed = m_Passed.at(change.usage);
    if (!change.pressed) {
      if (!passed || !m_Queue.Push(change)) {
        return false;
      }
      passed = false;
      return true;
    }
    const std::size_t releases = passed ? PassedCount() : PassedCount() + 1;
    if (Free() <= releases || !m_Queue.Push(change)) {
      return false;
    }
    passed = true;
    return true;
  }

  /**
   * @brief Takes the oldest change; the reader only.
   * @return The oldest change queued, or `std::nullopt` while there is none.
   */
  std::optional<KeyChange> Pop() { return m_Queue.Pop(); }

private:
  /**
   * @brief The places free, as the writer sees them.
   * @return From `0` to `Places - 1`. The reader only frees places, so it is
   *         never more than are free.
   */
  [[nodiscard]] std::size_t Free() const { return Places - 1 - m_Queue.Held(); }

  /**
   * @brief The keys passed on pressed and not released since.
   * @return From `0` to `kUsageCount`, `256`: the places kept for their
   *         releases.
   */
  [[nodiscard]] std::size_t PassedCount() const {
    return static_cast<std::size_t>(std::ranges::count(m_Passed, true));
  }

  /// The changes, `Places - 1` at most; empty at the start.
  SpscQueue<KeyChange, Places> m_Queue;
  /// One flag a usage, `true` while that key's last change queued is a press;
  /// all `false` at the start. Only the writer reads and writes it.
  std::array<bool, kUsageCount> m_Passed{};
};

}  // namespace input

#endif  // PRVSLY_CORE_INPUT_KEY_CHANGE_QUEUE_HPP_
