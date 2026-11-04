/**
 * @file log_queue.hpp
 * @brief The log's text on its way to the log file.
 *
 * Text is logged on any core, also from interrupts, and written to the
 * file by whichever core holds the file
 * (`boards/raspberry-pi/log/log_device.hpp`). The queue keeps the text in
 * between: a ring of bytes that drops what does not fit and counts it, so
 * the file can say how much went missing. It does no locking of its own;
 * `LogDevice` holds a spin lock around every call.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_LOG_LOG_QUEUE_HPP_
#define PRVSLY_CORE_LOG_LOG_QUEUE_HPP_

#include "core/memory/span_at.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

namespace prvsly {

/**
 * @brief A ring of bytes that counts what did not fit.
 *
 * The log device keeps one for the log file (`LogDevice`'s `m_Queue` in
 * `boards/raspberry-pi/log/log_device.hpp`).
 *
 * @tparam Capacity How many bytes it holds, `1` or more; the log device's
 *         queue holds `32768` (`kQueueBytes`). Text that comes while the
 *         queue is full is dropped, so a larger queue loses less of a burst
 *         before the file catches up.
 */
template <std::size_t Capacity>
class LogQueue {
  static_assert(Capacity > 0, "a queue holds at least one byte");

public:
  /**
   * @brief Appends as much of a text as fits, and counts the rest as
   *        dropped.
   * @param text The bytes to append, any number of them.
   * @return How many of them were appended, from `0`, when the queue is
   *         full, to all of them. The log device leaves the return unread:
   *         the rest is counted for `TakeDropped()`.
   */
  std::size_t Push(std::span<const char> text) {
    const std::size_t count = std::min(text.size(), Capacity - m_Length);
    for (std::size_t i = 0; i < count; i++) {
      At(std::span{m_Bytes}, (m_Read + m_Length + i) % Capacity) = At(text, i);
    }
    m_Length += count;
    m_Dropped += text.size() - count;
    return count;
  }

  /**
   * @brief Moves the oldest bytes out, as many as there are and fit.
   * @param out Where they go, any size. The log device takes a piece of
   *        `1024` bytes at a time (`kPieceBytes`, in `LogDevice::WritePiece`).
   * @return How many were moved, from `0`, when the queue is empty, up to
   *         the size of @p out.
   */
  std::size_t Take(std::span<char> out) {
    const std::size_t count = std::min(out.size(), m_Length);
    for (std::size_t i = 0; i < count; i++) {
      At(out, i) = At(std::span{m_Bytes}, (m_Read + i) % Capacity);
    }
    m_Read = (m_Read + count) % Capacity;
    m_Length -= count;
    return count;
  }

  /**
   * @brief How many bytes were dropped since the last call, whose count
   *        then starts again.
   *
   * The log device asks once a piece leaves the queue empty, and writes a
   * count other than `0` into the file as `"[n bytes of log lost]"`
   * (`LogDevice::WriteDroppedNote`).
   *
   * @return The bytes dropped, from `0`.
   */
  std::size_t TakeDropped() {
    const std::size_t dropped = m_Dropped;
    m_Dropped = 0;
    return dropped;
  }

  /**
   * @brief Whether there is text to write or a drop to report.
   *
   * The log device writes pieces while it is `true` (`LogDevice::Drain`,
   * `Flush` and `CloseFile`).
   *
   * @return `true` if either, `false` if the queue is empty and nothing was
   *         dropped.
   */
  [[nodiscard]] bool Pending() const { return m_Length != 0 || m_Dropped != 0; }

  /**
   * @brief Forgets the text and the drops.
   *
   * The log device clears the queue when it closes the file
   * (`LogDevice::CloseFile`), after writing what it could.
   */
  void Clear() {
    m_Read = 0;
    m_Length = 0;
    m_Dropped = 0;
  }

private:
  /// The ring, `Capacity` bytes; all `0` at the start.
  std::array<char, Capacity> m_Bytes{};
  /// Where the oldest byte is, from `0` to `Capacity - 1`; `0` at the start.
  std::size_t m_Read = 0;
  /// How many bytes it holds, from `0` to `Capacity`; `0` at the start.
  std::size_t m_Length = 0;
  /// Bytes that did not fit since `TakeDropped()` or `Clear()`, from `0`;
  /// `0` at the start.
  std::size_t m_Dropped = 0;
};

}  // namespace prvsly

#endif  // PRVSLY_CORE_LOG_LOG_QUEUE_HPP_
