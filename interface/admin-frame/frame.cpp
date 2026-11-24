/**
 * @file frame.cpp
 * @brief The order the admin decides a request in: see `frame.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-frame/frame.hpp"

#include "interface/admin-frame/origin.hpp"
#include "interface/admin-frame/reasons.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

namespace prvsly::admin {

namespace {

constexpr std::string_view kPathHealth = "/api/health";          ///< `GET`: whether the installation works.
constexpr std::string_view kPathSession = "/api/session";        ///< `GET`: what the session is; `POST`: signs in.
constexpr std::string_view kPathSessionEnd = "/api/session/end"; ///< `POST`: signs out.
constexpr std::string_view kPathPassword = "/api/password";      ///< `POST`: chooses the password.
constexpr std::string_view kKeyVersion = "version";              ///< Answered by `GET /api/health`: the build's version.
constexpr std::string_view kKeyConfigPath = "config_path";       ///< Answered by it: where the emulator's configuration is.
constexpr std::string_view kKeyConfigReadable = "config_readable";  ///< Answered by it: whether that file can be read.

/** @brief A route the frame answers itself, before it asks any set. */
enum class OwnRoute : std::uint8_t {
  kNone,      ///< None of the frame's own, so the sets are asked; the default.
  kHealth,    ///< `GET /api/health`: `Frame::ReportHealth()`.
  kSession,   ///< `GET /api/session`: `AccessRoutes::ReportSession()`.
  kSignIn,    ///< `POST /api/session`: `AccessRoutes::SignIn()`.
  kSignOut,   ///< `POST /api/session/end`: `AccessRoutes::SignOut()`.
  kPassword,  ///< `POST /api/password`: `AccessRoutes::ChoosePassword()`.
};

/** @brief One of the frame's own routes: the method and the path it is asked for with. */
struct OwnRouteEntry {
  http::Method method = http::Method::kGet;  ///< The method; `GET` by default.
  std::string_view path{};                   ///< The path without a query; empty by default.
  OwnRoute route = OwnRoute::kNone;          ///< Which route it is; `kNone` by default.
};

/// The frame's own routes, which `Frame::Handle()` answers and `Frame::Serves()` names.
constexpr std::array<OwnRouteEntry, 5> kOwnRoutes{{
    {http::Method::kGet, kPathHealth, OwnRoute::kHealth},
    {http::Method::kGet, kPathSession, OwnRoute::kSession},
    {http::Method::kPost, kPathSession, OwnRoute::kSignIn},
    {http::Method::kPost, kPathSessionEnd, OwnRoute::kSignOut},
    {http::Method::kPost, kPathPassword, OwnRoute::kPassword},
}};

/**
 * @brief Which of the frame's own routes a request asks for.
 * @param method The request's method.
 * @param path The request's path without its query.
 * @return The entry of `kOwnRoutes` with that method and path; `OwnRoute::kNone` for any other.
 */
OwnRoute OwnRouteOf(http::Method method, std::string_view path) {
  const auto found = std::ranges::find_if(kOwnRoutes, [method, path](const OwnRouteEntry &entry) { return entry.method == method && entry.path == path; });
  return found == kOwnRoutes.end() ? OwnRoute::kNone : found->route;
}

}  // namespace

void RefuseHead(int status, Answer &answer) {
  answer.CloseConnection();
  answer.Refuse(status, kReasonUnreadable);
}

void Frame::ReportHealth(Answer &answer) const {
  json::Writer &body = answer.Body();
  body.BeginObject();
  body.Key(kKeyVersion);
  body.String(m_pPlatform->Version());
  body.Key(kKeyConfigPath);
  body.String(m_pPlatform->ConfigPath());
  body.Key(kKeyConfigReadable);
  body.Bool(m_pPlatform->ConfigReadable());
  body.EndObject();
}

bool Frame::ServeRoutes(const Request &request, Answer &answer) {
  for (Routes *routes : m_Routes) {
    const RouteAccess access = routes->AccessOf(request.head->method, request.head->path);
    if (access == RouteAccess::kNone) {
      continue;
    }
    if (access == RouteAccess::kSession && !m_Access.SignedIn(request)) {
      answer.Refuse(http::kStatusForbidden, kReasonPasswordRequired);
    } else {
      routes->Handle(request, answer);
    }
    return true;
  }
  return false;
}

void Frame::ServeOthers(const Request &request, Answer &answer) {
  if (ServeRoutes(request, answer)) {
    return;
  }
  // A POST for a route nobody has looks the same to a browser without a session as one that needs it, so the 404 is for those signed in only.
  if (request.head->method == http::Method::kPost && !m_Access.SignedIn(request)) {
    answer.Refuse(http::kStatusForbidden, kReasonPasswordRequired);
  } else {
    answer.Refuse(http::kStatusNotFound, kReasonNotFound);
  }
}

bool Frame::RouteTakesBody(http::Method method, std::string_view path) const {
  const auto found = std::ranges::find_if(m_Routes, [method, path](const Routes *routes) { return routes->AccessOf(method, path) != RouteAccess::kNone; });
  return found != m_Routes.end() && (*found)->TakesBody(method, path);
}

bool Frame::Serves(http::Method method, std::string_view path) const { return OwnRouteOf(method, path) != OwnRoute::kNone || IsRegistered(m_Routes, method, path); }

void Frame::Power(PowerAction action) {
  if (m_pStarts != nullptr) {
    static_cast<void>(ResetAdminStarts(*m_pStarts));  // A count that stays is what a crash would leave; the restart goes ahead either way.
  }
  m_pPlatform->Power(action);
}

void Frame::Tick(double now) {
  for (Routes *routes : m_Routes) {
    routes->Tick(now);
  }
}

void Frame::Handle(const Request &request, Answer &answer) {
  ++m_nHandled;
  if (m_pProof != nullptr) {
    // A count the card refuses leaves this request uncounted; the request is answered either way.
    static_cast<void>(m_pProof->Arrives());
  }
  const http::RequestHead &head = *request.head;
  const bool body_follows = BodyFollows(head);
  if (body_follows) {
    // Only a sink reads such a body, and a refusal leaves it unread, so nothing would say where a next request begins.
    answer.CloseConnection();
  }
  if (!NamesThisMachine(head.host, m_pPlatform->Hostname())) {
    answer.Refuse(http::kStatusMisdirected, kReasonAnotherHost);
    return;
  }
  const bool posting = head.method == http::Method::kPost;
  if (posting && !FromThisPage(head.Header(kHeaderOrigin).value_or(std::string_view{}), head.host)) {
    answer.Refuse(http::kStatusForbidden, kReasonAnotherOrigin);
    return;
  }
  if (body_follows && !RouteTakesBody(head.method, head.path)) {
    answer.Refuse(http::kStatusContentTooLarge, kReasonTooLarge);
    return;
  }
  switch (OwnRouteOf(head.method, head.path)) {
    case OwnRoute::kHealth:
      ReportHealth(answer);
      break;
    case OwnRoute::kSession:
      m_Access.ReportSession(request, answer);
      break;
    case OwnRoute::kSignIn:
      m_Access.SignIn(request, answer);
      break;
    case OwnRoute::kSignOut:
      m_Access.SignOut(request, answer);
      break;
    case OwnRoute::kPassword:
      m_Access.ChoosePassword(request, answer);
      break;
    case OwnRoute::kNone:
      ServeOthers(request, answer);
      break;
  }
  if (answer.PowerRequested() && m_pStartCheck != nullptr && !m_pStartCheck->KernelStartable()) {
    answer.RefuseInstead(http::kStatusConflict, kReasonKernelNotStartable);
  }
}

}  // namespace prvsly::admin
