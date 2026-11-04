/**
 * @file frame.cpp
 * @brief The order the admin decides a request in: see `frame.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-frame/frame.hpp"

#include "interface/admin-frame/origin.hpp"
#include "interface/admin-frame/reasons.hpp"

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

void Frame::Get(const Request &request, Answer &answer) {
  if (request.head->path == kPathHealth) {
    ReportHealth(answer);
  } else if (request.head->path == kPathSession) {
    m_Access.ReportSession(request, answer);
  } else if (!ServeRoutes(request, answer)) {
    answer.Refuse(http::kStatusNotFound, kReasonNotFound);
  }
}

void Frame::Post(const Request &request, Answer &answer) {
  const std::string_view path = request.head->path;
  if (path == kPathSession) {
    m_Access.SignIn(request, answer);
  } else if (path == kPathSessionEnd) {
    m_Access.SignOut(request, answer);
  } else if (path == kPathPassword) {
    m_Access.ChoosePassword(request, answer);
  } else if (!ServeRoutes(request, answer)) {
    // A route nobody has looks the same to a browser without a session as one that needs it, so the 404 is for those signed in only.
    if (m_Access.SignedIn(request)) {
      answer.Refuse(http::kStatusNotFound, kReasonNotFound);
    } else {
      answer.Refuse(http::kStatusForbidden, kReasonPasswordRequired);
    }
  }
}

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
  const http::RequestHead &head = *request.head;
  const bool body_unread = head.content_length && *head.content_length > kBodyBytesMax;
  if (body_unread) {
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
  if (body_unread) {
    answer.Refuse(http::kStatusContentTooLarge, kReasonTooLarge);
    return;
  }
  if (posting) {
    Post(request, answer);
  } else {
    Get(request, answer);
  }
  if (answer.PowerRequested() && m_pStartCheck != nullptr && !m_pStartCheck->KernelStartable()) {
    answer.RefuseInstead(http::kStatusConflict, kReasonKernelNotStartable);
  }
}

}  // namespace prvsly::admin
