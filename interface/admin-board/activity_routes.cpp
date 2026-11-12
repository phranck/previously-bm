/**
 * @file activity_routes.cpp
 * @brief The routes about what the board is doing: see `activity_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-board/activity_routes.hpp"

#include "interface/admin-board/activity_readings.hpp"
#include "interface/admin-frame/stream_admission.hpp"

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
  ActivityStream *stream = AdmitStream(request, answer, m_Streams, m_Pool);
  if (stream == nullptr) {
    return;
  }
  stream->Open({.platform = m_pPlatform, .board = m_pBoard, .load = &m_Load, .count = &m_Streams, .source = request.source}, request.now);
  answer.OpenStream(*stream);
}

}  // namespace prvsly::admin
