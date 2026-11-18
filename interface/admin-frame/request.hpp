/**
 * @file request.hpp
 * @brief One request as the frame sees it: the head, the body, who sent it and when.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_REQUEST_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_REQUEST_HPP_

#include "interface/admin-access/source_address.hpp"
#include "interface/admin-http/request_head.hpp"

#include <cstddef>
#include <string_view>

namespace prvsly::admin {

/// The most bytes of a request's body the connection reads before the request
/// is handled: `65536`. A request that declares more is handed over with its
/// head alone (`BodyFollows()`), and answered `413`, with the connection ending
/// after the answer, unless its route takes the body as it arrives
/// (`Routes::TakesBody()`).
inline constexpr std::size_t kBodyBytesMax = std::size_t{64} * 1024;

/**
 * @brief Whether a request's body follows its head unread: it declares more than `kBodyBytesMax`, so the connection hands the request over once the head is whole, and only a sink a route gives the answer reads the body (`Answer::TakeBody()`).
 * @param head The request's head, read whole.
 * @return `true` if it declares more than `kBodyBytesMax` bytes; `false` for a body of at most that many and for none.
 */
[[nodiscard]] inline bool BodyFollows(const http::RequestHead &head) { return head.content_length.value_or(0) > kBodyBytesMax; }

/** @brief A request the connection has read. */
struct Request {
  const http::RequestHead *head = nullptr;  ///< The head, read whole; never null in a request the frame is given.
  std::string_view body;          ///< The body, `Content-Length` bytes of it; empty if the request has none or its body follows unread (`BodyFollows()`).
  SourceAddress source = 0;       ///< Where the request came from; `0` by default.
  double now = 0.0;               ///< The monotonic clock in seconds when the request was read; `0.0` by default.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_REQUEST_HPP_
