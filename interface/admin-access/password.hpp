/**
 * @file password.hpp
 * @brief The one secret the machine has, kept as a hash.
 *
 * Reading is open and changing anything needs the password. This file keeps
 * nothing but a hash of it, in the line `stored_hash.hpp` describes, and reads
 * that line on every check, so a removed file unclaims the machine at once.
 * There are three states and not two: a machine with no file is unclaimed and
 * takes a password from whoever asks first; a file that cannot be read or is
 * not a stored hash locks the machine, which refuses to sign anybody in and
 * to set a password, since taking it from anybody there would hand the machine
 * to whoever asks next. The hash takes working memory the caller gives and
 * hands the processor back now and then, so the emulator keeps its frames.
 * Pure, so `password_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_ACCESS_PASSWORD_HPP_
#define PRVSLY_INTERFACE_ADMIN_ACCESS_PASSWORD_HPP_

#include "core/text/utf8.hpp"
#include "interface/admin-access/password_file.hpp"
#include "interface/admin-access/stored_hash.hpp"
#include "interface/admin-crypto/scrypt.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::admin {

/// The fewest code points a password has: `8`.
inline constexpr std::size_t kPasswordShortest = 8;

/// The most code points a password has: `128`.
inline constexpr std::size_t kPasswordLongest = 128;

/// The most bytes a password has when every code point takes UTF-8's widest form: `512`.
inline constexpr std::size_t kPasswordBytesMax = kPasswordLongest * kUtf8BytesMax;

/// Whether the machine has a password.
enum class PasswordState : std::uint8_t {
  kUnclaimed,  ///< There is no file; the default. Whoever asks first sets the password.
  kClaimed,    ///< There is a file with a stored hash. Signing in and setting a password need the password.
  kLocked,     ///< There is a file that cannot be read or is no stored hash. Signing in and setting a password are refused.
};

/**
 * @brief Whether a text may be a password.
 * @param typed What was typed.
 * @return `true` for valid UTF-8 of `kPasswordShortest` to `kPasswordLongest` code points.
 */
[[nodiscard]] bool Acceptable(std::string_view typed);

/** @brief The password of this machine. */
class Password {
public:
  /**
   * @brief A password kept in a file.
   * @param file Where the line is kept; it outlives the password.
   * @param workspace Working memory for the hash, at least
   *        `crypto::ScryptWorkspaceBytes(cost)` bytes, 16 MiB at the shipped
   *        cost; it outlives the password, and its contents after a call are
   *        the password's work.
   * @param yield What the hash calls now and then to give the processor back; none, a null pointer, is fine.
   * @param cost The cost every hash is made and checked at, which the stored line names (`stored_hash.hpp`): the
   *        shipped cost, `crypto::ScryptCost{}`, by default and on every machine; a test that does not test the hash
   *        passes a cheaper one (`kRigScryptCost` in `interface/admin-frame/frame_rig.hpp`).
   */
  Password(PasswordFile &file, std::span<std::uint8_t> workspace, crypto::ScryptYield yield, crypto::ScryptCost cost = {})
      : m_pFile(&file), m_Workspace(workspace), m_Yield(yield), m_Cost(cost) {}

  /**
   * @brief Whether the machine has a password.
   * @return What the file says now.
   */
  [[nodiscard]] PasswordState State();

  /**
   * @brief Writes a new password over whatever was there.
   *
   * It does not look at the state: the caller decides who may set a password.
   *
   * @param typed What was typed.
   * @param salt A new salt of random bytes.
   * @return `false` if @p typed is not `Acceptable()`, the workspace is too
   *         small or the file cannot be replaced, and then the file is unchanged.
   */
  [[nodiscard]] bool Set(std::string_view typed, std::span<const std::uint8_t, kSaltBytes> salt);

  /**
   * @brief Whether what was typed is the password.
   * @param offered What the request carried; also empty.
   * @return `false` unless the machine is claimed and @p offered, hashed with
   *         the stored salt, is the stored hash. The hashes are compared in
   *         time that does not tell where they differ.
   */
  [[nodiscard]] bool Matches(std::string_view offered);

private:
  /** @brief What the file held at one reading. */
  struct Reading {
    PasswordState state = PasswordState::kUnclaimed;  ///< The state; `kUnclaimed` by default.
    StoredHash stored;                                 ///< The hash, for `kClaimed`; zeros otherwise.
  };

  /**
   * @brief Reads the file.
   * @return The state, and the stored hash if the machine is claimed.
   */
  [[nodiscard]] Reading Read();

  /**
   * @brief Hashes a text with a salt and writes the line in place of the file.
   * @param typed The text, which the caller has checked.
   * @param salt The salt.
   * @return `false` if the workspace is too small or the file cannot be replaced, and then the file is unchanged.
   */
  [[nodiscard]] bool Store(std::string_view typed, std::span<const std::uint8_t, kSaltBytes> salt);

  /**
   * @brief Hashes a password with a salt.
   * @param password Any text.
   * @param salt The salt.
   * @param hash Where the hash goes.
   * @return `false` if the workspace is too small, with @p hash untouched.
   */
  [[nodiscard]] bool Hash(std::string_view password, std::span<const std::uint8_t, kSaltBytes> salt, std::span<std::uint8_t, kHashBytes> hash);

  PasswordFile *m_pFile;                 ///< Where the line is kept; never null.
  std::span<std::uint8_t> m_Workspace;   ///< Working memory for the hash.
  crypto::ScryptYield m_Yield;           ///< Called by the hash now and then; may be null.
  crypto::ScryptCost m_Cost;             ///< The cost of every hash and of the stored line, from the constructor.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_ACCESS_PASSWORD_HPP_
