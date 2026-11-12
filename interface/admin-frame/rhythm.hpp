/**
 * @file rhythm.hpp
 * @brief When something a stream does every so often is due: an event it sends, or a look it takes.
 *
 * The server asks a stream at every step whether an event is due, and its
 * steps fall wherever they fall, so a stream keeps its pace by when the last
 * one was due rather than by when it was asked. Pure, so `rhythm_test.cpp`
 * tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_RHYTHM_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_RHYTHM_HPP_

namespace prvsly::admin {

/** @brief When something done every so often is due, at the pace it keeps. */
class Rhythm {
public:
  /** @brief A rhythm. @param every The seconds between two times it is due, more than `0`. */
  explicit Rhythm(double every) : m_Every(every) {}

  /** @brief Makes it due at once. @param now The time in seconds on the server's clock. */
  void Restart(double now) { m_Due = now; }

  /** @brief Whether it is due. @param now The time in seconds on the server's clock. @return `true` from the due time on. */
  [[nodiscard]] bool IsDue(double now) const { return now >= m_Due; }

  /**
   * @brief Notes that what was due is done.
   * @param now The time in seconds on the server's clock.
   *
   * The next time is due one interval after the one that was due, so a steady
   * stream keeps its pace and does not drift by the step the server moves in.
   * One that fell behind is due one interval from now, so it does not catch up
   * in a burst.
   */
  void Done(double now) {
    const double next = m_Due + m_Every;
    m_Due = next > now ? next : now + m_Every;
  }

private:
  double m_Every = 0.0;  ///< The seconds between two times it is due; the constructor sets it, `0.0` before.
  double m_Due = 0.0;    ///< The time it is due next; `0.0` by default.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_RHYTHM_HPP_
