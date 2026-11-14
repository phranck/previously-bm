/**
 * @file test_routes.cpp
 * @brief The routes only a test build has: see `test_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-test/test_routes.hpp"

#include "core/numbers/whole_number.hpp"
#include "core/profiler/recording.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-http/query.hpp"
#include "interface/admin-http/request_head.hpp"
#include "interface/admin-http/response_head.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::admin {

namespace {

constexpr std::string_view kPathScreen = "/api/test/screen";  ///< `GET`: the screen.
constexpr std::string_view kPathKey = "/api/test/key";        ///< `POST`: a key.
constexpr std::string_view kPathMouse = "/api/test/mouse";    ///< `POST`: the mouse.
constexpr std::string_view kPathCard = "/api/test/card";      ///< `POST`: the test card.
constexpr std::string_view kPathRemoveWifi = "/api/test/remove-wifi";  ///< `POST`: removes the Wi-Fi file.
constexpr std::string_view kPathLog = "/api/test/log";        ///< `GET`: the log.
constexpr std::string_view kPathClaimCode = "/api/test/claim-code";  ///< `GET`: the claim code the screen shows.
constexpr std::string_view kPathProfileStart = "/api/test/profile-start";  ///< `POST`: starts a profile.
constexpr std::string_view kPathProfileStop = "/api/test/profile-stop";    ///< `POST`: stops the profile.
constexpr std::string_view kPathProfile = "/api/test/profile";             ///< `GET`: the stopped recording.
constexpr std::string_view kKeyCode = "code";                 ///< The key of the claim code in its answer.
constexpr std::string_view kKeyPeriodUs = "period_us";        ///< The key of the time between two samples, in the query of a start and in a stop's answer.
constexpr std::string_view kKeySecondsHeld = "seconds_held";  ///< The key of the seconds a stopped recording holds, in a stop's answer.
constexpr std::string_view kKeyBytes = "bytes";               ///< The key of a stopped recording's size, in a stop's answer.
constexpr std::string_view kKeyCores = "cores";               ///< The key of the cores' figures, in a stop's answer.
constexpr std::string_view kKeyBytesWritten = "bytes_written";  ///< The key of the bytes a core wrote, in a core's figures.
constexpr std::string_view kKeyRecordsOverwritten = "records_overwritten";  ///< The key of the records that gave way to newer ones, in a core's figures.

constexpr std::string_view kTypeScreen = "image/x-portable-pixmap";  ///< The content type of the screen.
constexpr std::string_view kTypeLog = "text/plain; charset=utf-8";   ///< The content type of the log.
constexpr std::string_view kTypeProfile = "application/octet-stream";  ///< The content type of a recording.

/// What stands between two parameters of a query: `&`. The profile's routes take one parameter at most.
constexpr char kParameterSeparator = '&';
/// The most digits a `period_us` is written with: `6`, as many as `profiler::kPeriodMaxUs` has.
constexpr std::size_t kPeriodDigitsMax = 6;
/// The places after the point of `seconds_held`: `3`, down to a millisecond.
constexpr unsigned kSecondsHeldPlaces = 3;

/// The reason of a machine that shows no claim code: answered `404`.
constexpr std::string_view kReasonNoClaimCode = "test.no-claim-code";
/// The reason of a log that cannot be read: answered `503`.
constexpr std::string_view kReasonLogUnreadable = "test.log-unreadable";
/// The reason of a request of the profile's routes with a body, which none of them takes: answered `400`.
constexpr std::string_view kReasonProfileBody = "test.profile-body";
/// The reason of a query the route does not take, any at all for a stop and a download: answered `400`.
constexpr std::string_view kReasonProfileQuery = "test.profile-query";
/// The reason of a `period_us` that is no period (`PeriodOf()`), or one the machine does not sample at: answered `400`.
constexpr std::string_view kReasonProfilePeriod = "test.profile-period";
/// The reason of a start, or a download, while a recording runs: answered `409`.
constexpr std::string_view kReasonProfileRecording = "test.profile-recording";
/// The reason of a start while a download goes out: answered `409`.
constexpr std::string_view kReasonProfileDownloading = "test.profile-downloading";
/// The reason of a stop while no recording runs: answered `409`.
constexpr std::string_view kReasonProfileNotRecording = "test.profile-not-recording";
/// The reason of a download before the first recording: answered `404`.
constexpr std::string_view kReasonNoProfile = "test.no-profile";
/// The reason of a start the machine has no memory for: answered `503`.
constexpr std::string_view kReasonProfileNoMemory = "test.profile-no-memory";
/// The reason of a start or a stop that a core did not answer: answered `503`.
constexpr std::string_view kReasonProfileCoreSilent = "test.profile-core-silent";

/** @brief What the query of a start asks for. */
struct PeriodAsked {
  std::uint32_t period_us = profiler::kPeriodDefaultUs;  ///< The time between two samples of a core, in microseconds; `profiler::kPeriodDefaultUs` by default, which an empty query asks for.
  std::string_view refusal{};                            ///< Why the query is refused with `400`: `kReasonProfileQuery` or `kReasonProfilePeriod`; empty by default, for a query the route takes.
};

/**
 * @brief The period a value of `period_us` names.
 * @param value The value, as it is written in the query.
 * @return The period in microseconds; `std::nullopt` unless @p value is one to `kPeriodDigitsMax` decimal digits and nothing else, of a number from `profiler::kPeriodMinUs` to `profiler::kPeriodMaxUs`.
 */
std::optional<std::uint32_t> PeriodOf(std::string_view value) {
  if (value.size() > kPeriodDigitsMax) {
    return std::nullopt;
  }
  const std::optional<std::uint32_t> period = WholeNumber<std::uint32_t>(value);
  if (!period || *period < profiler::kPeriodMinUs || *period > profiler::kPeriodMaxUs) {
    return std::nullopt;
  }
  return period;
}

/**
 * @brief Reads the query of a start.
 * @param query The request's query; empty for none.
 * @return The period it asks for, or why it is refused: any parameter but one `period_us`, a second `period_us` among them, with `kReasonProfileQuery`, and a `period_us` that is no period with `kReasonProfilePeriod`.
 */
PeriodAsked PeriodAskedBy(std::string_view query) {
  if (query.empty()) {
    return {};
  }
  const std::optional<std::string_view> value = query.find(kParameterSeparator) == std::string_view::npos ? http::QueryValue(query, kKeyPeriodUs) : std::nullopt;
  if (!value) {
    return {.refusal = kReasonProfileQuery};
  }
  const std::optional<std::uint32_t> period = PeriodOf(*value);
  if (!period) {
    return {.refusal = kReasonProfilePeriod};
  }
  return {.period_us = *period};
}

/**
 * @brief Refuses a request of the profile's routes that has a body, which none of them takes.
 * @param request The request.
 * @param answer Where the refusal goes: `400` with `kReasonProfileBody`.
 * @return `true` if the request has a body and is refused.
 */
bool RefusedForBody(const Request &request, Answer &answer) {
  if (request.body.empty()) {
    return false;
  }
  answer.Refuse(http::kStatusBadRequest, kReasonProfileBody);
  return true;
}

/**
 * @brief Refuses a stop or a download that has a query, which neither takes.
 * @param request The request.
 * @param answer Where the refusal goes: `400` with `kReasonProfileQuery`.
 * @return `true` if the request has a query and is refused.
 */
bool RefusedForQuery(const Request &request, Answer &answer) {
  if (request.head->query.empty()) {
    return false;
  }
  answer.Refuse(http::kStatusBadRequest, kReasonProfileQuery);
  return true;
}

/**
 * @brief Writes what a stop answers.
 * @param stopped The stopped recording's figures.
 * @param body Where they go: `period_us`, `seconds_held` with `kSecondsHeldPlaces` places, `bytes`, and `cores` with one object of `bytes_written` and `records_overwritten` for each core the machine has.
 */
void WriteStopped(const ProfileStopped &stopped, json::Writer &body) {
  const std::span<const ProfileCore> cores = std::span(stopped.cores).first(std::min(stopped.core_count, stopped.cores.size()));
  body.BeginObject();
  body.Key(kKeyPeriodUs);
  body.Integer(stopped.period_us);
  body.Key(kKeySecondsHeld);
  body.Decimal(stopped.seconds_held, kSecondsHeldPlaces);
  body.Key(kKeyBytes);
  body.Integer(static_cast<std::int64_t>(stopped.bytes));
  body.Key(kKeyCores);
  body.BeginArray();
  for (const ProfileCore &core : cores) {
    body.BeginObject();
    body.Key(kKeyBytesWritten);
    body.Integer(static_cast<std::int64_t>(core.bytes_written));
    body.Key(kKeyRecordsOverwritten);
    body.Integer(static_cast<std::int64_t>(core.records_overwritten));
    body.EndObject();
  }
  body.EndArray();
  body.EndObject();
}

}  // namespace

RouteAccess TestRoutes::AccessOf(http::Method method, std::string_view path) const {
  if (method == http::Method::kGet && path == kPathClaimCode) {
    return RouteAccess::kPublic;
  }
  const bool is_get = method == http::Method::kGet && (path == kPathScreen || path == kPathLog || path == kPathProfile);
  const bool is_post = method == http::Method::kPost && (path == kPathKey || path == kPathMouse || path == kPathCard || path == kPathRemoveWifi ||
                                                         path == kPathProfileStart || path == kPathProfileStop);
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
  if (!lease->Held().Assign(screenshot.ppm)) {
    lease->Release();
    answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
    return;
  }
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

void TestRoutes::StartProfile(const Request &request, Answer &answer) {
  if (RefusedForBody(request, answer)) {
    return;
  }
  const PeriodAsked asked = PeriodAskedBy(request.head->query);
  if (!asked.refusal.empty()) {
    answer.Refuse(http::kStatusBadRequest, asked.refusal);
    return;
  }
  // A download reads the records where they lie, and a start writes over them.
  if (m_Profiles.LentCount() > 0) {
    answer.Refuse(http::kStatusConflict, kReasonProfileDownloading);
    return;
  }
  switch (m_pMachine->StartProfile(asked.period_us)) {
    case ProfileStart::kStarted:
      answer.Succeed();
      break;
    case ProfileStart::kRecording:
      answer.Refuse(http::kStatusConflict, kReasonProfileRecording);
      break;
    case ProfileStart::kBadPeriod:
      answer.Refuse(http::kStatusBadRequest, kReasonProfilePeriod);
      break;
    case ProfileStart::kNoMemory:
      answer.Refuse(http::kStatusUnavailable, kReasonProfileNoMemory);
      break;
    case ProfileStart::kCoreSilent:
      answer.Refuse(http::kStatusUnavailable, kReasonProfileCoreSilent);
      break;
  }
}

void TestRoutes::StopProfile(const Request &request, Answer &answer) {
  if (RefusedForBody(request, answer) || RefusedForQuery(request, answer)) {
    return;
  }
  const ProfileStopped stopped = m_pMachine->StopProfile();
  switch (stopped.outcome) {
    case ProfileStop::kStopped:
      WriteStopped(stopped, answer.Body());
      break;
    case ProfileStop::kNotRecording:
      answer.Refuse(http::kStatusConflict, kReasonProfileNotRecording);
      break;
    case ProfileStop::kCoreSilent:
      answer.Refuse(http::kStatusUnavailable, kReasonProfileCoreSilent);
      break;
  }
}

void TestRoutes::ShowProfile(const Request &request, Answer &answer) {
  if (RefusedForBody(request, answer) || RefusedForQuery(request, answer)) {
    return;
  }
  BodyLeases<profiler::RecordingBytes, kTestProfilesLent>::Lease *lease = m_Profiles.Take();
  if (lease == nullptr) {
    answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
    return;
  }
  switch (m_pMachine->OpenProfile(lease->Held())) {
    case ProfileOpen::kOpened:
      answer.SetSource(*lease, kTypeProfile);
      break;
    case ProfileOpen::kRecording:
      lease->Release();
      answer.Refuse(http::kStatusConflict, kReasonProfileRecording);
      break;
    case ProfileOpen::kNone:
      lease->Release();
      answer.Refuse(http::kStatusNotFound, kReasonNoProfile);
      break;
  }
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
  } else if (path == kPathProfileStart) {
    StartProfile(request, answer);
  } else if (path == kPathProfileStop) {
    StopProfile(request, answer);
  } else if (path == kPathProfile) {
    ShowProfile(request, answer);
  } else {
    ShowLog(answer);
  }
}

}  // namespace prvsly::admin
