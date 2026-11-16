/**
 * @file spsc_queue.hpp
 * @brief A queue between one writer and one reader on different cores.
 *
 * The USB interrupt on core 0 writes key events; the emulator on core 1
 * reads them. The writer only moves the head and the reader only the tail;
 * each publishes its move with a release store and sees the other's with
 * an acquire load, so an item is written before the reader can take it and
 * read before the writer can reuse its place (SEI CERT CON02-C rules out
 * `volatile` and bare barriers for it). A full queue drops what comes.
 *
 * Pure, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_CONCURRENCY_SPSC_QUEUE_HPP_
#define PRVSLY_CORE_CONCURRENCY_SPSC_QUEUE_HPP_

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <optional>
#include <span>

namespace input {

/**
 * @brief A single producer, single consumer queue.
 *
 * Three queues of key changes use it: the Pi's USB keyboards' to the
 * emulator (`input::KeyChangeQueue` in `core/input/key_change_queue.hpp`,
 * which `input::Keyboards` sizes by its `kKeyQueuePlaces`), the test API's
 * typed keys (`interface/test-api/testapi.cpp`, sized by its own
 * `kKeyQueuePlaces`) and the desktop simulator's keys
 * (`prvsly::desktop::SimInput` in `boards/desktop/input/sim_input.hpp`,
 * sized by `kQueuePlaces`). While the reader takes nothing, the queue fills
 * up: the keyboards then drop a new press but keep a place for each release
 * they owe, the simulator loses the change, and the test API answers that
 * the emulator is not reading keys.
 *
 * @tparam T The items, copied in by `Push()` and `PushAll()` and out by
 *         `Pop()`: any copyable type with a default.
 * @tparam Size Its places, `2` or more. It holds `Size - 1` items, because
 *         one place stays free to tell a full queue from an empty one.
 */
template <typename T, std::size_t Size>
class SpscQueue {
public:
  /**
   * @brief Adds an item; the writer only.
   * @param item Any item; it is copied into the queue.
   * @return `true` once the item is queued; `false` if the queue is full,
   *         and then the item is dropped.
   */
  bool Push(const T &item) {
    const std::size_t head = m_nHead.load(std::memory_order_relaxed);
    const std::size_t next = (head + 1) % Size;
    if (next == m_nTail.load(std::memory_order_acquire)) {
      return false;
    }
    m_Items.at(head) = item;
    m_nHead.store(next, std::memory_order_release);
    return true;
  }

  /**
   * @brief Adds several items, all of them or none; the writer only.
   *
   * The head moves once for all of them, so the reader finds them
   * together: a key's press and release, for one.
   *
   * @param items The items, in order; none to `Size - 1` of them.
   * @return `true` once all of them are queued; `false` if they don't all
   *         fit, and then none is added.
   */
  bool PushAll(std::span<const T> items) {
    const std::size_t head = m_nHead.load(std::memory_order_relaxed);
    const std::size_t room = Size - 1 - Between(m_nTail.load(std::memory_order_acquire), head);
    if (items.size() > room) {
      return false;
    }
    std::size_t place = head;
    for (const T &item : items) {
      m_Items.at(place) = item;
      place = (place + 1) % Size;
    }
    m_nHead.store(place, std::memory_order_release);
    return true;
  }

  /**
   * @brief Takes the oldest item; the reader only.
   * @return The oldest item, or `std::nullopt` if the queue is empty.
   */
  std::optional<T> Pop() {
    const std::size_t tail = m_nTail.load(std::memory_order_relaxed);
    if (tail == m_nHead.load(std::memory_order_acquire)) {
      return std::nullopt;
    }
    const T item = m_Items.at(tail);
    m_nTail.store((tail + 1) % Size, std::memory_order_release);
    return item;
  }

  /**
   * @brief Copies the oldest items out without taking them; the reader only.
   *
   * They stay in the queue, and count in `Held()`, until `Drop()` takes them:
   * the sound's job writes the samples to the device first, so the emulator
   * counts them as queued all the while.
   *
   * @param out Where they go, oldest first; any size.
   * @return How many were copied: as many as @p out has room for, or all the
   *         queue holds if that is fewer.
   */
  std::size_t Peek(std::span<T> out) const {
    const std::size_t tail = m_nTail.load(std::memory_order_relaxed);
    const std::size_t count = std::min(out.size(), Between(tail, m_nHead.load(std::memory_order_acquire)));
    auto place = out.begin();
    for (std::size_t index = 0; index < count; ++index, ++place) {
      *place = m_Items.at((tail + index) % Size);
    }
    return count;
  }

  /**
   * @brief Takes the oldest items, as `Peek()` copied them; the reader only.
   * @param count How many, any; more than the queue holds takes all of them.
   */
  void Drop(std::size_t count) {
    const std::size_t tail = m_nTail.load(std::memory_order_relaxed);
    const std::size_t dropped = std::min(count, Between(tail, m_nHead.load(std::memory_order_acquire)));
    m_nTail.store((tail + dropped) % Size, std::memory_order_release);
  }

  /**
   * @brief How many items the queue holds; either side.
   * @return From `0` to `Size - 1`. The writer reads at least what is left,
   *         since the reader only takes; the reader reads at most what is
   *         there, since the writer only adds.
   */
  [[nodiscard]] std::size_t Held() const {
    const std::size_t tail = m_nTail.load(std::memory_order_acquire);
    return Between(tail, m_nHead.load(std::memory_order_acquire));
  }

private:
  /**
   * @brief The items from one place up to another.
   * @param from The first place, `0` to `Size - 1`.
   * @param to The place after the last, `0` to `Size - 1`.
   * @return The places from @p from up to @p to, wrapping at the end: `0` to `Size - 1`.
   */
  static std::size_t Between(std::size_t from, std::size_t to) { return (to + Size - from) % Size; }

  /// The places, `Size` of them, each holding `T`'s default at the start.
  std::array<T, Size> m_Items{};
  /// The writer's next place, from `0` to `Size - 1`; `0` at the start. The
  /// queue is empty while it equals `m_nTail`.
  std::atomic<std::size_t> m_nHead{0};
  /// The reader's next place, from `0` to `Size - 1`; `0` at the start. The
  /// queue is full while it is the place after `m_nHead`.
  std::atomic<std::size_t> m_nTail{0};
};

}  // namespace input

#endif  // PRVSLY_CORE_CONCURRENCY_SPSC_QUEUE_HPP_
