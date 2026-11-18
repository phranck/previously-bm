/**
 * @file kernel_routes.cpp
 * @brief The route that installs a new kernel: see `kernel_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-kernel/kernel_routes.hpp"

#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-http/response_head.hpp"

#include <cstdint>

namespace prvsly::admin {

RouteAccess KernelRoutes::AccessOf(http::Method method, std::string_view path) const {
  return method == http::Method::kPost && path == kKernelRoute ? RouteAccess::kSession : RouteAccess::kNone;
}

void KernelRoutes::Handle(const Request &request, Answer &answer) {
  const std::uint64_t length = request.head->content_length.value_or(0);
  if (length == 0) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  if (length > kKernelBytesMax) {
    answer.Refuse(http::kStatusContentTooLarge, kReasonTooLarge);
    return;
  }
  if (m_Upload.Busy()) {
    answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
    return;
  }
  if (!m_Upload.Begin()) {
    answer.Refuse(http::kStatusUnavailable, kReasonKernelNotKept);
    return;
  }
  answer.TakeBody(m_Upload);
}

}  // namespace prvsly::admin
