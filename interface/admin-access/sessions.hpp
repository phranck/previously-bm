/**
 * @file sessions.hpp
 * @brief Which browsers are signed in.
 *
 * A browser that gave the password holds a session rather than the secret, so
 * what sits in the browser opens this one machine for a month. Sessions are in
 * memory. Only a restart the kernel performs keeps them: it writes each
 * identifier with the seconds it has left to the card (`Kept()`,
 * `kept_sessions_text.hpp`), and the next start reads them once, removes the
 * file and signs them in again (`Restore()`). Any other end of the run, a power
 * cut or a crash, signs everybody out. The table is fixed: when it is full, a session that has run
 * out makes room, and after that the one used least recently. The identifier a
 * lookup is given is compared with every slot, in time that does not tell
 * which slot matched. Time is a monotonic clock in seconds that the caller
 * reads; this file reads none. Pure, so `sessions_test.cpp` tests it on the
 * host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_ACCESS_SESSIONS_HPP_
#define PRVSLY_INTERFACE_ADMIN_ACCESS_SESSIONS_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::admin {

/// The random bytes of a session: `32`, which is 256 bits.
inline constexpr std::size_t kSessionBytes = 32;

/// The characters of a session's identifier: `64`, its bytes as hex.
inline constexpr std::size_t kSessionIdChars = kSessionBytes * 2;

/// The most sessions held at once: `16`.
inline constexpr std::size_t kSessionsMax = 16;

/// How long a session is held: `2592000` seconds, 30 days. The cookie lasts as long.
inline constexpr double kSessionSeconds = 30.0 * 24.0 * 60.0 * 60.0;

/// The name of the cookie a browser keeps its session in: `previously_session`.
inline constexpr std::string_view kSessionCookie = "previously_session";

/// A session's identifier as the cookie carries it: `kSessionIdChars` lower-case hex characters.
using SessionId = std::array<char, kSessionIdChars>;

/** @brief A held session as `Sessions::Kept()` gives it, to be held again after a restart. */
struct KeptSession {
  bool used = false;                             ///< Whether a session is kept here; `false` by default.
  std::array<std::uint8_t, kSessionBytes> id{};  ///< Its random bytes; zeros by default.
  double expires_at = 0.0;                       ///< The clock at which it stops being held; `0.0` by default.

  /**
   * @brief Whether two are the same session with the same end.
   * @param other The other.
   * @return `true` where every member is the same.
   */
  bool operator==(const KeptSession &other) const = default;
};

/// Every slot of the table as kept: `kSessionsMax` of them, trivially copyable, so one core can publish them for another (`core/concurrency/seqlock.hpp`).
using KeptSessions = std::array<KeptSession, kSessionsMax>;

/** @brief The browsers that are signed in. */
class Sessions {
public:
  /**
   * @brief An empty table.
   * @param lasting How long a session is held, in seconds; `kSessionSeconds` by
   *        default. Zero or less holds none.
   */
  explicit Sessions(double lasting = kSessionSeconds) : m_Lasting(lasting) {}

  /**
   * @brief Opens a session.
   * @param random `kSessionBytes` bytes from a source of randomness.
   * @param now The clock in seconds.
   * @return The identifier, held from @p now for the time this table lasts. If
   *         all slots are in use, a session that has run out is replaced, or
   *         else the one used least recently.
   */
  [[nodiscard]] SessionId Open(std::span<const std::uint8_t, kSessionBytes> random, double now);

  /**
   * @brief Whether a session is held.
   * @param identifier What the cookie carried: `kSessionIdChars` lower-case hex characters; anything else is none.
   * @param now The clock in seconds.
   * @return `true` for a session that was opened and has not run out or been ended; it then counts as used at @p now.
   */
  [[nodiscard]] bool Holds(std::string_view identifier, double now);

  /**
   * @brief Ends a session.
   * @param identifier Which; what is not a held session ends nothing.
   */
  void Forget(std::string_view identifier);

  /** @brief Signs every browser out, which a new password means. */
  void ForgetThemAll();

  /**
   * @brief The sessions as they are now, to be kept across a restart.
   * @return One entry per slot: the bytes and the end of each held session,
   *         and an unused entry for every slot without one.
   */
  [[nodiscard]] KeptSessions Kept() const;

  /**
   * @brief Holds the sessions a restart kept again.
   * @param kept What `Kept()` gave before the restart, its ends on the clock
   *        @p now is read from. A session that has run out by @p now is not
   *        held again, and none is held for longer than the table holds a new
   *        one from @p now.
   * @param now The clock in seconds.
   */
  void Restore(const KeptSessions &kept, double now);

private:
  /** @brief One place in the table. */
  struct Slot {
    bool used = false;                          ///< Whether a session is here; `false` by default.
    std::array<std::uint8_t, kSessionBytes> id{};  ///< Its random bytes; zeros by default.
    double expires_at = 0.0;                    ///< The clock at which it stops being held; `0.0` by default.
    double last_used = 0.0;                     ///< The clock when it was opened or last found; `0.0` by default.
  };

  /**
   * @brief Finds the slot of a session.
   * @param identifier A cookie's value.
   * @return The slot, or `nullptr` if it names no session. Every slot is compared.
   */
  [[nodiscard]] Slot *Find(std::string_view identifier);

  /**
   * @brief Chooses the slot a new session takes.
   * @param now The clock in seconds.
   * @return An unused slot, or one that has run out, or the one used least recently.
   */
  [[nodiscard]] Slot &RoomAt(double now);

  double m_Lasting;                       ///< How long a session is held, in seconds.
  std::array<Slot, kSessionsMax> m_Slots{};  ///< The table; all unused at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_ACCESS_SESSIONS_HPP_
