/**
 * @file attempts.hpp
 * @brief How often each source has got the password wrong lately.
 *
 * Counted by source address and by nothing else, because there is one secret
 * here and no accounts to count against. What this buys is that a machine on
 * the network cannot work through a list of passwords at network speed, which
 * is the one attack a hash alone does not answer. A source's count starts at
 * its first wrong answer and ends a window later. The table is fixed: when it
 * is full, the source whose window started first makes room. Time is a
 * monotonic clock in seconds that the caller reads; this file reads none.
 * Pure, so `attempts_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_ACCESS_ATTEMPTS_HPP_
#define PRVSLY_INTERFACE_ADMIN_ACCESS_ATTEMPTS_HPP_

#include "interface/admin-access/source_address.hpp"

#include <array>
#include <cstddef>

namespace prvsly::admin {

/// How many wrong answers a source gets before it is refused: `10`.
inline constexpr unsigned kWrongAttempts = 10;

/// Over how many seconds wrong answers are counted: `300`.
inline constexpr double kWrongWindowSeconds = 300.0;

/// The most sources counted at once: `32`.
inline constexpr std::size_t kSourcesMax = 32;

/** @brief The sources that got the password wrong lately. */
class Attempts {
public:
  /**
   * @brief An empty table.
   * @param allowed How many wrong answers a source gets before it is refused; `kWrongAttempts` by default.
   * @param window Over how many seconds they are counted; `kWrongWindowSeconds` by default. Zero or less forgets them at once.
   */
  explicit Attempts(unsigned allowed = kWrongAttempts, double window = kWrongWindowSeconds)  // NOLINT(bugprone-easily-swappable-parameters): a count and a time
      : m_Allowed(allowed), m_Window(window) {}

  /**
   * @brief Whether a source is refused for now.
   * @param source Where the request came from.
   * @param now The clock in seconds.
   * @return `true` if it got the password wrong `allowed` times within the window.
   */
  [[nodiscard]] bool TooMany(SourceAddress source, double now);

  /**
   * @brief Counts one wrong answer.
   * @param source Where it came from.
   * @param now The clock in seconds. If the source's window has passed, this starts a new one.
   */
  void Wrong(SourceAddress source, double now);

  /**
   * @brief Forgets a source's wrong answers, which a right one earns.
   * @param source Where the right answer came from.
   */
  void Forget(SourceAddress source);

private:
  /** @brief One place in the table. */
  struct Slot {
    bool used = false;           ///< Whether a source is here; `false` by default.
    SourceAddress source = 0;    ///< Which; `0` by default.
    unsigned count = 0;          ///< Its wrong answers in the window; `0` by default.
    double window_start = 0.0;   ///< The clock at its first wrong answer in the window; `0.0` by default.
  };

  /**
   * @brief Finds the slot of a source whose window has not passed.
   * @param source Any address.
   * @param now The clock in seconds.
   * @return The slot, or `nullptr` if there is none or its window has passed, in which case it is freed.
   */
  [[nodiscard]] Slot *Find(SourceAddress source, double now);

  unsigned m_Allowed;                     ///< Wrong answers before a source is refused.
  double m_Window;                        ///< Seconds they are counted over.
  std::array<Slot, kSourcesMax> m_Slots{};  ///< The table; all unused at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_ACCESS_ATTEMPTS_HPP_
