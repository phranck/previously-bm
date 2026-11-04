/**
 * @file access_routes.cpp
 * @brief The password and session routes: see `access_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-frame/access_routes.hpp"

#include "core/text/utf8.hpp"
#include "interface/admin-access/random_check.hpp"
#include "interface/admin-access/stored_hash.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-http/cookie.hpp"
#include "interface/admin-json/json_reader.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::admin {

namespace {

constexpr std::string_view kKeyPassword = "password";           ///< The key both password routes read.
constexpr std::string_view kKeyCode = "code";                   ///< The key of the claim code, which `POST /api/password` reads for a claim.
constexpr std::string_view kKeyClaimed = "claimed";             ///< Answered by `GET /api/session`: whether the machine has a password.
constexpr std::string_view kKeyLocked = "locked";               ///< Answered by it: whether the password file cannot be read.
constexpr std::string_view kKeySignedIn = "signed_in";          ///< Answered by it: whether the browser is signed in.
constexpr std::string_view kKeySmallest = "smallest";           ///< Answered by it: the fewest code points of a password.
constexpr std::string_view kKeyLargest = "largest";             ///< Answered by it: the most code points of a password.
constexpr std::string_view kHeaderCookie = "cookie";            ///< The request header the session comes in.
constexpr std::size_t kPasswordBytesMax = kPasswordLongest * kUtf8BytesMax;  ///< A password of the most code points, each as wide as UTF-8 makes one.

/**
 * @brief Whether a source of randomness gave two draws that look sound.
 * @param platform The machine.
 * @return `true` if two draws of a session's size succeeded and look like random bytes.
 */
bool RandomnessWorks(Platform &platform) {
  std::array<std::uint8_t, kSessionBytes> first{};
  std::array<std::uint8_t, kSessionBytes> second{};
  return platform.FillRandom(first) && platform.FillRandom(second) && DrawLooksSound(first, second);
}

/**
 * @brief The session a request carries.
 * @param request The request.
 * @return The value of the session cookie; `std::nullopt` if the request has none.
 */
std::optional<std::string_view> SessionCookieOf(const Request &request) {
  return http::CookieValue(request.head->Header(kHeaderCookie).value_or(std::string_view{}), kSessionCookie);
}

}  // namespace

AccessRoutes::AccessRoutes(Platform &platform, Password *password, Sessions &sessions, Attempts &attempts)
    : m_pPlatform(&platform), m_pPassword(password), m_pSessions(&sessions), m_pAttempts(&attempts), m_bRandomSound(RandomnessWorks(platform)) {
  std::array<std::uint8_t, kClaimCodeRandomBytes> random{};
  if (m_bRandomSound && platform.FillRandom(random)) {
    static_cast<void>(m_Code.Draw(random));  // Without a code nobody can claim the machine until the next start, which is the safe side.
  }
}

std::optional<std::string_view> AccessRoutes::ClaimCodeShown() {
  if (m_pPassword == nullptr || m_pPassword->State() != PasswordState::kUnclaimed) {
    return std::nullopt;
  }
  return m_Code.Text();
}

bool AccessRoutes::SignedIn(const Request &request) {
  const std::optional<std::string_view> cookie = SessionCookieOf(request);
  return cookie && m_pSessions->Holds(*cookie, request.now);
}

AccessRoutes::PasswordBody AccessRoutes::ReadPasswordBody(std::string_view body, std::span<char> buffer, std::span<char, kClaimCodeDigits> code_buffer) {
  if (body.empty()) {
    return {};
  }
  json::Document document;
  const std::array<std::string_view, 2> allowed{kKeyPassword, kKeyCode};
  if (!document.Parse(body) || !document.Root().OnlyMembers(allowed)) {
    return {.state = BodyState::kUnreadable, .text = {}, .code = {}};
  }
  PasswordBody read;
  const std::optional<json::Value> code = document.Root().Member(kKeyCode);
  const std::optional<std::size_t> code_length = code ? code->Text(code_buffer) : std::nullopt;
  if (code_length) {
    read.code = {code_buffer.data(), *code_length};
  }
  const std::optional<json::Value> member = document.Root().Member(kKeyPassword);
  const std::optional<std::size_t> length = member ? member->Text(buffer) : std::nullopt;
  if (length) {
    read.state = BodyState::kGiven;
    read.text = {buffer.data(), *length};
  }
  return read;
}

void AccessRoutes::ReportSession(const Request &request, Answer &answer) {
  const PasswordState state = m_pPassword != nullptr ? m_pPassword->State() : PasswordState::kUnclaimed;
  json::Writer &body = answer.Body();
  body.BeginObject();
  body.Key(kKeyClaimed);
  body.Bool(state == PasswordState::kClaimed);
  body.Key(kKeyLocked);
  body.Bool(state == PasswordState::kLocked);
  body.Key(kKeySignedIn);
  body.Bool(SignedIn(request));
  body.Key(kKeySmallest);
  body.Integer(static_cast<std::int64_t>(kPasswordShortest));
  body.Key(kKeyLargest);
  body.Integer(static_cast<std::int64_t>(kPasswordLongest));
  body.EndObject();
}

void AccessRoutes::HandOverSession(const Request &request, Answer &answer) {
  std::array<std::uint8_t, kSessionBytes> random{};
  if (!m_pPlatform->FillRandom(random)) {
    answer.Refuse(http::kStatusUnavailable, kReasonNoRandomness);
    return;
  }
  answer.OpenSession(m_pSessions->Open(random, request.now));
  answer.Succeed();
}

void AccessRoutes::SignIn(const Request &request, Answer &answer) {
  if (m_pAttempts->TooMany(request.source, request.now)) {
    answer.Refuse(http::kStatusTooManyRequests, kReasonTooManyAttempts);
    return;
  }
  if (m_pPassword != nullptr && m_pPassword->State() == PasswordState::kLocked) {
    answer.Refuse(http::kStatusUnavailable, kReasonPasswordUnreadable);
    return;
  }
  if (!m_bRandomSound) {
    answer.Refuse(http::kStatusUnavailable, kReasonNoRandomness);
    return;
  }
  std::array<char, kPasswordBytesMax> buffer{};
  std::array<char, kClaimCodeDigits> code_buffer{};
  const PasswordBody typed = ReadPasswordBody(request.body, buffer, code_buffer);
  if (typed.state == BodyState::kUnreadable) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  if (m_pPassword == nullptr || typed.state != BodyState::kGiven || !m_pPassword->Matches(typed.text)) {
    m_pAttempts->Wrong(request.source, request.now);
    answer.Refuse(http::kStatusForbidden, kReasonPasswordRefused);
    return;
  }
  m_pAttempts->Forget(request.source);
  HandOverSession(request, answer);
}

void AccessRoutes::SignOut(const Request &request, Answer &answer) {
  const std::optional<std::string_view> cookie = SessionCookieOf(request);
  if (cookie) {
    m_pSessions->Forget(*cookie);
  }
  answer.EndSession();
  answer.Succeed();
}

void AccessRoutes::ChoosePassword(const Request &request, Answer &answer) {
  if (m_pPassword == nullptr) {
    answer.Refuse(http::kStatusUnavailable, kReasonNowhereToKeep);
    return;
  }
  const PasswordState state = m_pPassword->State();
  if (state == PasswordState::kLocked) {
    answer.Refuse(http::kStatusUnavailable, kReasonPasswordUnreadable);
    return;
  }
  if (!m_bRandomSound) {
    answer.Refuse(http::kStatusUnavailable, kReasonNoRandomness);
    return;
  }
  if (state == PasswordState::kClaimed && !SignedIn(request)) {
    answer.Refuse(http::kStatusForbidden, kReasonPasswordRequired);
    return;
  }
  const bool claiming = state == PasswordState::kUnclaimed;
  if (claiming && m_pAttempts->TooMany(request.source, request.now)) {
    answer.Refuse(http::kStatusTooManyRequests, kReasonTooManyAttempts);
    return;
  }
  std::array<char, kPasswordBytesMax> buffer{};
  std::array<char, kClaimCodeDigits> code_buffer{};
  const PasswordBody typed = ReadPasswordBody(request.body, buffer, code_buffer);
  if (typed.state == BodyState::kUnreadable) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  // The code comes before the password's rule, so a source without it learns nothing but that it is wrong.
  if (claiming && !m_Code.Matches(typed.code)) {
    m_pAttempts->Wrong(request.source, request.now);
    answer.Refuse(http::kStatusForbidden, kReasonClaimCodeRefused);
    return;
  }
  if (typed.state != BodyState::kGiven || !Acceptable(typed.text)) {
    answer.Refuse(http::kStatusBadRequest, kReasonNotAcceptable);
    return;
  }
  std::array<std::uint8_t, kSaltBytes> salt{};
  if (!m_pPlatform->FillRandom(salt)) {
    answer.Refuse(http::kStatusUnavailable, kReasonNoRandomness);
    return;
  }
  if (!m_pPassword->Set(typed.text, salt)) {
    answer.Refuse(http::kStatusUnavailable, kReasonCannotBeKept);
    return;
  }
  if (claiming) {
    m_Code.Spend();
    m_pAttempts->Forget(request.source);
  }
  m_pSessions->ForgetThemAll();
  HandOverSession(request, answer);
}

}  // namespace prvsly::admin
