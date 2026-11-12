/**
 * @file stream_admission.hpp
 * @brief Whether a browser may open one of a route's event streams, and which one it gets.
 *
 * A stream is a request a page makes of itself, so one whose `Origin` names
 * another page is refused, as the frame refuses a POST from one. One that
 * names no page is let in, as a browser may leave `Origin` out of a `GET` to
 * its own origin. A stream of the route has to be free, and the route's
 * `StreamCount` has to have a place left for the request's source and in all.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_STREAM_ADMISSION_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_STREAM_ADMISSION_HPP_

#include "interface/admin-frame/answer.hpp"
#include "interface/admin-frame/origin.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-frame/request.hpp"
#include "interface/admin-frame/stream_count.hpp"
#include "interface/admin-http/response_head.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>

namespace prvsly::admin {

/**
 * @brief Lets a request open one of a route's streams, or refuses it.
 * @tparam Stream The route's kind of stream: an `EventStream` whose `InUse()` says whether a browser holds it.
 * @tparam kPoolSize How many streams the route keeps, as many as its count lets in.
 * @param request The request.
 * @param answer Where a refusal goes: `403` with `kReasonAnotherOrigin` for a request whose `Origin` names another page than this machine's (`FromThisPage()`); `503` with `kReasonTooManyStreams` where no stream of @p pool is free or @p count has no place for the request's source.
 * @param count The places of the route's streams.
 * @param pool The route's streams.
 * @return A free stream of @p pool, whose place @p count holds for the request's source until the stream gives it back; the caller opens it. `nullptr` if @p answer refuses the request, and then no place is held.
 */
template <typename Stream, std::size_t kPoolSize>
[[nodiscard]] Stream *AdmitStream(const Request &request, Answer &answer, StreamCount &count, std::array<Stream, kPoolSize> &pool) {
  const std::string_view origin = request.head->Header(kHeaderOrigin).value_or(std::string_view{});
  if (!origin.empty() && !FromThisPage(origin, request.head->host)) {
    answer.Refuse(http::kStatusForbidden, kReasonAnotherOrigin);
    return nullptr;
  }
  const auto free_stream = std::ranges::find_if(pool, [](const Stream &stream) { return !stream.InUse(); });
  if (free_stream == pool.end() || !count.Take(request.source)) {
    answer.Refuse(http::kStatusUnavailable, kReasonTooManyStreams);
    return nullptr;
  }
  return &*free_stream;
}

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_STREAM_ADMISSION_HPP_
