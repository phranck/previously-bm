/**
 * @file body_sink.hpp
 * @brief Where the body of a request goes when it is larger than the connection's buffer, such as a new kernel for the card.
 *
 * A route that takes such a body hands its answer a sink
 * (`Answer::TakeBody()`). The connection then gives the sink the body's bytes
 * as they arrive, in the pieces the socket hands over, and has it write the
 * answer once the body is whole. A connection that ends before that tells the
 * sink, which drops what it took. Only a route whose set says it takes such a
 * body (`Routes::TakesBody()`) is handed the request; the frame answers every
 * other one `413` before its route sees it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_BODY_SINK_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_BODY_SINK_HPP_

#include <span>

namespace prvsly::admin {

class Answer;

/** @brief A body that is taken piece by piece as it arrives. */
class BodySink {
public:
  BodySink() = default;
  BodySink(const BodySink &) = delete;
  BodySink &operator=(const BodySink &) = delete;
  BodySink(BodySink &&) = delete;
  BodySink &operator=(BodySink &&) = delete;
  virtual ~BodySink() = default;

  /**
   * @brief Takes the next bytes of the body.
   * @param bytes The bytes, in the order they arrived, never more than the body has left; valid only during the call.
   *
   * A sink that cannot keep them takes the rest all the same and says so in
   * its answer, so the connection reads the body to its end.
   */
  virtual void Take(std::span<const char> bytes) = 0;

  /**
   * @brief Writes the answer once the body is whole.
   * @param answer Where the answer goes; empty when called, except that it ends the connection if the request's answer would have.
   */
  virtual void Finish(Answer &answer) = 0;

  /** @brief Hears that the connection ended before the body was whole; the sink drops what it took. */
  virtual void Abandon() = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_BODY_SINK_HPP_
