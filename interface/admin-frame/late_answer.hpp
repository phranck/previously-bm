/**
 * @file late_answer.hpp
 * @brief An answer that comes once a long job is done, while the admin answers the other requests.
 *
 * A route whose job runs elsewhere (`JobRunner`) leaves the answer to its
 * job with `Answer::Await()`. The connection then holds the request and asks
 * at every step of the server (`Connection::Pump()`) whether the answer is
 * ready, and has it written into a fresh answer once it is. The late answer
 * belongs to the route, not to the connection, and outlives it; the
 * connection tells it when it ends without having taken the answer, so the
 * route knows nobody waits for it any more.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_LATE_ANSWER_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_LATE_ANSWER_HPP_

namespace prvsly::admin {

class Answer;

/** @brief The answer a connection waits for while a long job runs. */
class LateAnswer {
public:
  LateAnswer() = default;
  LateAnswer(const LateAnswer &) = delete;
  LateAnswer &operator=(const LateAnswer &) = delete;
  LateAnswer(LateAnswer &&) = delete;
  LateAnswer &operator=(LateAnswer &&) = delete;
  virtual ~LateAnswer() = default;

  /**
   * @brief Whether the job is done, so the answer can be written.
   * @return `true` once it is; `false` while it runs.
   */
  [[nodiscard]] virtual bool Ready() const = 0;

  /**
   * @brief Writes the answer, once `Ready()` says so; the connection calls it once.
   * @param answer A fresh answer, which says `Connection: close` already where the request asked for it.
   */
  virtual void Write(Answer &answer) = 0;

  /** @brief Takes note that the connection that waited has ended without the answer: the peer is gone, or the server is closing. The connection calls it once, when it is destroyed, unless it took the answer. */
  virtual void Dropped() = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_LATE_ANSWER_HPP_
