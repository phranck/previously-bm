/**
 * @file access_routes.hpp
 * @brief The routes about who may change something: the session's state, signing in and out, and choosing the password.
 *
 * `GET /api/session` says what the machine is and whether the browser is signed
 * in. `POST /api/session` takes the password and hands back a session,
 * `POST /api/session/end` ends it, and `POST /api/password` sets the password
 * and signs the browser in with it. Both password routes take the key
 * `password`, and `POST /api/password` takes `code` beside it, the claim code
 * a machine without a password shows on its screen (`ClaimCode`); a body with
 * any other key or that is no JSON object is refused. Pure, so
 * `frame_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_ACCESS_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_ACCESS_ROUTES_HPP_

#include "interface/admin-access/attempts.hpp"
#include "interface/admin-access/claim_code.hpp"
#include "interface/admin-access/password.hpp"
#include "interface/admin-access/sessions.hpp"
#include "interface/admin-frame/answer.hpp"
#include "interface/admin-frame/platform.hpp"
#include "interface/admin-frame/request.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::admin {

/**
 * @brief The session a request carries, which the routes here and the Terminal's (`TerminalRoutes`) check against `Sessions`.
 * @param request The request.
 * @return The value of the `kSessionCookie` cookie; `std::nullopt` if the request has none.
 */
[[nodiscard]] std::optional<std::string_view> SessionCookieOf(const Request &request);

/** @brief The routes about the password and the session. */
class AccessRoutes {
public:
  /**
   * @brief The routes over the machine's password, sessions and attempts.
   *
   * Draws two blocks of random bytes to find out whether the source of
   * randomness works; if it does not, signing in and choosing a password are
   * refused with `kReasonNoRandomness`. Then draws the claim code of this
   * start; without one a machine without a password cannot be claimed until
   * the next start.
   *
   * @param platform The machine; it outlives the routes.
   * @param password The machine's password; `nullptr` if it has nothing to keep one with, and then signing in
   *        never succeeds and choosing one is refused with `kReasonNowhereToKeep`. It outlives the routes.
   * @param sessions The browsers that are signed in; it outlives the routes.
   * @param attempts How often each source got the password wrong; it outlives the routes.
   */
  AccessRoutes(Platform &platform, Password *password, Sessions &sessions, Attempts &attempts);

  /**
   * @brief Whether the request carries a session that is held.
   * @param request The request; its `Cookie` header and its time are read.
   * @return `true` if the cookie `kSessionCookie` names a held session; it then counts as used.
   */
  [[nodiscard]] bool SignedIn(const Request &request);

  /**
   * @brief Answers `GET /api/session`.
   *
   * The body is `{"claimed":bool,"locked":bool,"signed_in":bool,"smallest":8,"largest":128}`.
   * The last two numbers are `kPasswordShortest` and `kPasswordLongest`, so the page says the rule that
   * is applied. `locked` is `true` for a machine whose password file exists and cannot be read.
   *
   * @param request The request.
   * @param answer Where the answer goes.
   */
  void ReportSession(const Request &request, Answer &answer);

  /**
   * @brief Answers `POST /api/session`: the password for a session.
   *
   * A source with too many wrong answers lately gets `429`, also with the right password. A wrong or
   * missing password, and a machine without one, get `403` alike, and count as a wrong answer. A right one
   * is forgotten against the source and opens a session.
   *
   * @param request The request; the body is `{"password": "..."}`.
   * @param answer Where the answer goes.
   */
  void SignIn(const Request &request, Answer &answer);

  /**
   * @brief Answers `POST /api/session/end`: ends the browser's session and takes its cookie away.
   * @param request The request.
   * @param answer Where the answer goes.
   */
  void SignOut(const Request &request, Answer &answer);

  /**
   * @brief Answers `POST /api/password`: sets the machine's password and signs the browser in with it.
   *
   * A machine without a password takes one only with the claim code it shows
   * on its screen: a source with too many wrong answers lately gets `429`, a
   * missing or wrong code `403` with `kReasonClaimCodeRefused`, which counts as
   * a wrong answer, and the right one is spent by the claim. Once it has a
   * password, only a signed-in browser may change it, and needs no code. Every
   * other session ends.
   *
   * @param request The request; the body is `{"password": "...", "code": "..."}`, the code only for a claim.
   * @param answer Where the answer goes.
   */
  void ChoosePassword(const Request &request, Answer &answer);

  /**
   * @brief The claim code the machine shows on its screen.
   * @return The code while the machine has no password and the code is not spent; `std::nullopt` otherwise, and for a machine with nowhere to keep a password.
   */
  [[nodiscard]] std::optional<std::string_view> ClaimCodeShown();

private:
  /** @brief What a body held of the password. */
  enum class BodyState : std::uint8_t {
    kUnreadable,  ///< The body is no JSON object, or has a key other than `password` and `code`.
    kNoPassword,  ///< The body is an object with no usable password: none, not a string, or longer than a password can be; the default.
    kGiven,       ///< The body has a password string.
  };

  /** @brief The password and the code a body held. */
  struct PasswordBody {
    BodyState state = BodyState::kNoPassword;  ///< What the body held of the password; `kNoPassword` by default.
    std::string_view text;                     ///< For `kGiven`: the password, a view into the buffer given; empty otherwise and by default.
    std::string_view code;                     ///< The code, a view into the code's buffer; empty if the body has none or one that is no string of at most `kClaimCodeDigits` characters, and by default.
  };

  /**
   * @brief Reads the password and the code out of a body.
   * @param body The request's body; empty is an object without keys.
   * @param buffer Where the unescaped password goes.
   * @param code_buffer Where the unescaped code goes.
   * @return What the body held.
   */
  [[nodiscard]] static PasswordBody ReadPasswordBody(std::string_view body, std::span<char> buffer, std::span<char, kClaimCodeDigits> code_buffer);

  /**
   * @brief Opens a session for the browser.
   * @param request The request, for the clock.
   * @param answer Where the session goes; refused with `kReasonNoRandomness` if the randomness fails.
   */
  void HandOverSession(const Request &request, Answer &answer);

  Platform *m_pPlatform;     ///< The machine; never null.
  Password *m_pPassword;     ///< The password; `nullptr` if there is nowhere to keep one.
  Sessions *m_pSessions;     ///< The browsers signed in; never null.
  Attempts *m_pAttempts;     ///< The wrong answers by source; never null.
  bool m_bRandomSound = false;  ///< Whether the source of randomness passed the check made at construction; `false` until it did.
  ClaimCode m_Code;             ///< The claim code of this start, drawn at construction; none if the draw failed.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_ACCESS_ROUTES_HPP_
