/**
 * @file activity_routes.cpp
 * @brief The routes about what the board is doing: see `activity_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-board/activity_routes.hpp"

#include "interface/admin-board/activity_readings.hpp"
#include "interface/admin-frame/origin.hpp"
#include "interface/admin-frame/reasons.hpp"

#include <algorithm>

namespace prvsly::admin {

namespace {

constexpr std::string_view kPathActivity = "/api/activity";                ///< `GET`: everything Activity Monitor draws, once.
constexpr std::string_view kPathStream = "/api/activity/stream";           ///< `GET`: the same, as a stream of events.

}  // namespace

RouteAccess ActivityRoutes::AccessOf(http::Method method, std::string_view path) const {
  if (method == http::Method::kGet && (path == kPathActivity || path == kPathStream)) {
    return RouteAccess::kPublic;
  }
  return RouteAccess::kNone;
}

void ActivityRoutes::Handle(const Request &request, Answer &answer) {
  if (request.head->path == kPathStream) {
    OpenStream(request, answer);
    return;
  }
  json::Writer &body = answer.Body();
  body.BeginObject();
  WriteRestMembers(body, ReadRest(*m_pPlatform, *m_pBoard, m_Load, m_Sampler, request.now));
  WriteCoresMember(body, m_Sampler.Cores(*m_pBoard, request.now));
  body.EndObject();
}

void ActivityRoutes::Tick(double now) { m_Load.Update(now, *m_pBoard); }

void ActivityRoutes::OpenStream(const Request &request, Answer &answer) {
  const std::string_view origin = request.head->Header(kHeaderOrigin).value_or(std::string_view{});
  if (!origin.empty() && !FromThisPage(origin, request.head->host)) {
    answer.Refuse(http::kStatusForbidden, kReasonAnotherOrigin);
    return;
  }
  if (!m_Streams.Take(request.source)) {
    answer.Refuse(http::kStatusUnavailable, kReasonTooManyStreams);
    return;
  }
  // The count lets in as many streams as the pool holds and a stream gives its place back as it is freed, so one is free.
  const auto free_stream = std::ranges::find_if(m_Pool, [](const ActivityStream &stream) { return !stream.InUse(); });
  free_stream->Open({.platform = m_pPlatform, .board = m_pBoard, .load = &m_Load, .count = &m_Streams, .source = request.source}, request.now);
  answer.OpenStream(*free_stream);
}

}  // namespace prvsly::admin
