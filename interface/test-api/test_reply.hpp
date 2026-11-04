/**
 * @file test_reply.hpp
 * @brief What a test endpoint answers: a status and, for a refusal, why.
 *
 * The admin's test routes
 * (`interface/admin-test/test_routes.hpp`) turn a reply into an answer,
 * so the reply knows nothing of them. It knows nothing of Circle either, so
 * the admin's tests can stand in for the machine on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_TEST_API_TEST_REPLY_HPP_
#define PRVSLY_INTERFACE_TEST_API_TEST_REPLY_HPP_

#include <span>
#include <string_view>

namespace prvsly {

/// The status of a request carried out: `200`.
inline constexpr int kTestReplyOk = 200;

/// The character a refusal's text ends with: `'\n'`, which `TestApiReply::Reason()` leaves out of the reason the admin's routes answer.
inline constexpr char kTestReplyLineEnd = '\n';

/** @brief What a test endpoint answers, apart from the body of a screenshot. */
struct TestApiReply {
  /// The HTTP status: `200` (`kTestReplyOk`) for a request carried out,
  /// whose body is `{"ok":true}`; `400` for a value missing or outside its
  /// range; `500` for a picture of a size that can't be sent; `503` for an
  /// emulator that did not take it. `200` by default.
  int status = kTestReplyOk;
  /// Why not, as plain text ending in a line end (`kTestReplyLineEnd`),
  /// a literal that ends in its terminating zero; empty with `200`, and by
  /// default.
  std::string_view text{};

  /**
   * @brief The text without its line end, as the reason of a refusal.
   * @return `text` up to, not including, a trailing `kTestReplyLineEnd`; empty if `text` is.
   */
  [[nodiscard]] constexpr std::string_view Reason() const {
    return !text.empty() && text.back() == kTestReplyLineEnd ? text.substr(0, text.size() - 1) : text;
  }
};

/** @brief The answer to a screenshot: the reply, and the picture if the reply is `200`. */
struct TestApiScreenshot {
  /// Whether it worked, and why not; `200` by default.
  TestApiReply reply{};
  /// The PPM, valid until the next screenshot is taken; empty unless `reply`
  /// is `200`, and by default.
  std::span<const unsigned char> ppm{};
};

}  // namespace prvsly

#endif  // PRVSLY_INTERFACE_TEST_API_TEST_REPLY_HPP_
