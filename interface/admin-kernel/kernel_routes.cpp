/**
 * @file kernel_routes.cpp
 * @brief The route that installs a new kernel: see `kernel_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-kernel/kernel_routes.hpp"

#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-http/query_number.hpp"
#include "interface/admin-http/response_head.hpp"

#include <cstddef>
#include <optional>
#include <span>

namespace prvsly::admin {

namespace {

constexpr std::string_view kKeyOffset = "offset";  ///< The query key of where a piece belongs.
constexpr std::string_view kKeyTotal = "total";    ///< The query key of the length of the whole kernel.

}  // namespace

RouteAccess KernelRoutes::AccessOf(http::Method method, std::string_view path) const {
  return method == http::Method::kPost && path == kKernelRoute ? RouteAccess::kSession : RouteAccess::kNone;
}

void KernelRoutes::Handle(const Request &request, Answer &answer) {
  const std::string_view query = request.head->query;
  const std::optional<long> total = http::QueryNumber(query, kKeyTotal, {.minimum = 1, .maximum = static_cast<long>(kKernelBytesMax)});
  const std::optional<long> offset = total ? http::QueryNumber(query, kKeyOffset, {.minimum = 0, .maximum = *total}) : std::nullopt;
  if (!total || !offset) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  const std::span<const char> piece(request.body.data(), request.body.size());
  switch (m_Upload.Receive(static_cast<std::size_t>(*offset), static_cast<std::size_t>(*total), piece)) {
    case UploadResult::kStored:
    case UploadResult::kComplete:
      answer.Succeed();
      break;
    case UploadResult::kBadRange:
      answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
      break;
    case UploadResult::kOutOfOrder:
      answer.Refuse(http::kStatusConflict, kReasonKernelOutOfOrder);
      break;
    case UploadResult::kStoreFailed:
      answer.Refuse(http::kStatusUnavailable, kReasonKernelNotKept);
      break;
  }
}

}  // namespace prvsly::admin
