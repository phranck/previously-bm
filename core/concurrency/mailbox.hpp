/**
 * @file mailbox.hpp
 * @brief One request at a time with what it carries, which any core posts and
 *        one core takes up.
 *
 * The admin asks the emulator to set a drive, to eject a disk or to make a
 * blank floppy, and the emulator takes the request up at its next tick
 * (`emulator/previous/machine/requests.cpp`). A `Mailbox` holds one such
 * request. A poster claims the empty box, writes its letter in and marks the
 * box full. The taker copies the letter out of a full box and empties it.
 * While the box is not empty, every other post is refused, so a letter is
 * never written while it is read.
 *
 * The claim is a compare and exchange, so of two posters only one writes.
 * Marking the box full releases the letter to the taker's acquire, and
 * emptying it releases the taker's copy to the next poster's claim (SEI CERT
 * CON02-C).
 *
 * Any number of cores post, and one core takes: a second taker could copy a
 * letter the first one has already let go.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_CONCURRENCY_MAILBOX_HPP_
#define PRVSLY_CORE_CONCURRENCY_MAILBOX_HPP_

#include <atomic>
#include <cstdint>
#include <optional>

namespace prvsly {

/**
 * @brief One letter at a time, which any core posts and one core takes.
 * @tparam Letter What a request carries. It is copied in and out, so it holds
 *         no pointer into the poster's memory.
 */
template <typename Letter>
class Mailbox {
public:
  /**
   * @brief Posts a letter if the box is empty: any core.
   * @param letter What the taker gets.
   * @return `true` once the letter is in; `false` while another letter waits
   *         or is being written, and the box keeps that one.
   */
  [[nodiscard]] bool Post(const Letter &letter) {
    State empty = State::Empty;
    if (!m_State.compare_exchange_strong(empty, State::Writing, std::memory_order_acquire, std::memory_order_relaxed)) {
      return false;
    }
    m_Letter = letter;
    m_State.store(State::Full, std::memory_order_release);
    return true;
  }

  /**
   * @brief Takes the letter out if one waits: the taking core only.
   * @return The letter, after which the box is empty for the next post;
   *         nothing while the box is empty or a letter is still being written.
   */
  [[nodiscard]] std::optional<Letter> Take() {
    if (m_State.load(std::memory_order_acquire) != State::Full) {
      return std::nullopt;
    }
    std::optional<Letter> letter(m_Letter);
    m_State.store(State::Empty, std::memory_order_release);
    return letter;
  }

  /**
   * @brief Whether a letter is in the box or on its way in: any core.
   * @return `true` from a post's claim until the letter is taken; `false`
   *         while the box is empty.
   */
  [[nodiscard]] bool Holds() const { return m_State.load(std::memory_order_acquire) != State::Empty; }

private:
  /** @brief Where the box stands. */
  enum class State : std::uint8_t {
    Empty,    ///< No letter; a post may claim the box. The start, and what each take leaves.
    Writing,  ///< A poster has claimed the box and writes its letter; every other post is refused.
    Full,     ///< A letter waits for the taker; every other post is refused.
  };

  /// Where the box stands; `State::Empty` at the start.
  std::atomic<State> m_State{State::Empty};
  /// The last letter posted, valid while the box is full; a default letter at
  /// the start.
  Letter m_Letter{};
};

}  // namespace prvsly

#endif  // PRVSLY_CORE_CONCURRENCY_MAILBOX_HPP_
