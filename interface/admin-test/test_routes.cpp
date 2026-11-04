/**
 * @file test_routes.cpp
 * @brief The routes only a test build has: see `test_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-test/test_routes.hpp"

#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-http/response_head.hpp"

namespace prvsly::admin {

namespace {

constexpr std::string_view kPathScreen = "/api/test/screen";  ///< `GET`: the screen.
constexpr std::string_view kPathKey = "/api/test/key";        ///< `POST`: a key.
constexpr std::string_view kPathMouse = "/api/test/mouse";    ///< `POST`: the mouse.
constexpr std::string_view kPathCard = "/api/test/card";      ///< `POST`: the test card.
constexpr std::string_view kPathRemoveWifi = "/api/test/remove-wifi";  ///< `POST`: removes the Wi-Fi file.
constexpr std::string_view kPathLog = "/api/test/log";        ///< `GET`: the log.
constexpr std::string_view kPathClaimCode = "/api/test/claim-code";  ///< `GET`: the claim code the screen shows.
constexpr std::string_view kKeyCode = "code";                 ///< The key of the claim code in its answer.

constexpr std::string_view kTypeScreen = "image/x-portable-pixmap";  ///< The content type of the screen.
constexpr std::string_view kTypeLog = "text/plain; charset=utf-8";   ///< The content type of the log.

/// The reason of a machine that shows no claim code: answered `404`.
constexpr std::string_view kReasonNoClaimCode = "test.no-claim-code";
/// The reason of a log that cannot be read: answered `503`.
constexpr std::string_view kReasonLogUnreadable = "test.log-unreadable";

}  // namespace

RouteAccess TestRoutes::AccessOf(http::Method method, std::string_view path) const {
  if (method == http::Method::kGet && path == kPathClaimCode) {
    return RouteAccess::kPublic;
  }
  const bool is_get = method == http::Method::kGet && (path == kPathScreen || path == kPathLog);
  const bool is_post = method == http::Method::kPost && (path == kPathKey || path == kPathMouse || path == kPathCard || path == kPathRemoveWifi);
  return is_get || is_post ? RouteAccess::kSession : RouteAccess::kNone;
}

void TestRoutes::Respond(const TestApiReply &reply, Answer &answer) {
  if (reply.status == kTestReplyOk) {
    answer.Succeed();
  } else {
    answer.Refuse(reply.status, reply.Reason());
  }
}

void TestRoutes::ShowScreen(Answer &answer) {
  const TestApiScreenshot screenshot = m_pMachine->Screen();
  if (screenshot.reply.status != kTestReplyOk) {
    Respond(screenshot.reply, answer);
    return;
  }
  BodyLeases<HeldBytesBody, kTestScreensLent>::Lease *lease = m_Screens.Take();
  if (lease == nullptr) {
    answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
    return;
  }
  // The capture's buffer is the machine's one, which the next picture taken writes over, so the answer sends a copy of its own.
  lease->Held().Assign(screenshot.ppm);
  answer.SetSource(*lease, kTypeScreen);
}

void TestRoutes::ShowLog(Answer &answer) {
  const OpenedBody log = m_pMachine->OpenLog();
  switch (log.outcome) {
    case BodyOpen::kOpened:
      answer.SetSource(*log.body, kTypeLog);
      break;
    case BodyOpen::kAbsent:
      answer.Refuse(http::kStatusUnavailable, kReasonLogUnreadable);
      break;
    case BodyOpen::kBusy:
      answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
      break;
  }
}

void TestRoutes::ShowClaimCode(Answer &answer) {
  const std::optional<std::string_view> code = m_pMachine->ClaimCode();
  if (!code) {
    answer.Refuse(http::kStatusNotFound, kReasonNoClaimCode);
    return;
  }
  json::Writer &body = answer.Body();
  body.BeginObject();
  body.Key(kKeyCode);
  body.String(*code);
  body.EndObject();
}

void TestRoutes::Handle(const Request &request, Answer &answer) {
  const std::string_view path = request.head->path;
  const std::string_view query = request.head->query;
  if (path == kPathClaimCode) {
    ShowClaimCode(answer);
  } else if (path == kPathScreen) {
    ShowScreen(answer);
  } else if (path == kPathKey) {
    Respond(m_pMachine->Key(query), answer);
  } else if (path == kPathMouse) {
    Respond(m_pMachine->Mouse(query), answer);
  } else if (path == kPathCard) {
    Respond(m_pMachine->Card(query), answer);
  } else if (path == kPathRemoveWifi) {
    Respond(m_pMachine->RemoveWifi(), answer);
  } else {
    ShowLog(answer);
  }
}

}  // namespace prvsly::admin
