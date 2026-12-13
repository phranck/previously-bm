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
 *
 * The file may instead hold the password line a card's first start took over
 * from Raspberry Pi Imager (`KindOfImagerLine()` in `stored_hash.hpp`). Such a
 * machine is claimed as well, and the password typed into the Imager signs
 * in. A password set here replaces it with an scrypt line.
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

#include <array>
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

/**
 * @brief The working memory a password needs.
 * @param cost The cost its scrypt hashes are made and checked at; the shipped cost, `crypto::ScryptCost{}`, by default.
 * @return The bytes that hold an scrypt hash at @p cost and the check of a
 *         yescrypt line of Raspberry Pi Imager (`crypto::kYescryptWorkspaceBytes`),
 *         whichever needs more: 16,792,703 at the shipped cost.
 */
[[nodiscard]] std::size_t PasswordWorkspaceBytes(crypto::ScryptCost cost = {});

/// Whether the machine has a password.
enum class PasswordState : std::uint8_t {
  kUnclaimed,  ///< There is no file; the default. Whoever asks first sets the password.
  kClaimed,    ///< There is a file with a stored hash or a line of Raspberry Pi Imager. Signing in and setting a password need the password.
  kLocked,     ///< There is a file that cannot be read or holds neither. Signing in and setting a password are refused.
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
   * @param workspace Working memory for the hash, `PasswordWorkspaceBytes(cost)`
   *        bytes, 16 MiB at the shipped cost; it outlives the password, and
   *        its contents after a call are the password's work. With at least
   *        `crypto::ScryptWorkspaceBytes(cost)` bytes scrypt lines are made
   *        and checked and a yescrypt line matches nothing.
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
   *         the stored salt, is the stored hash, or hashes to the stored line
   *         of Raspberry Pi Imager. The hashes are compared in time that does
   *         not tell where they differ.
   */
  [[nodiscard]] bool Matches(std::string_view offered);

private:
  /** @brief What the file held at one reading. */
  struct Reading {
    PasswordState state = PasswordState::kUnclaimed;  ///< The state; `kUnclaimed` by default.
    StoredHash stored;                                 ///< The hash, for `kClaimed` with an scrypt line; zeros otherwise.
    /// How the line is hashed, for `kClaimed` with a line of Raspberry Pi Imager; `ImagerLineKind::kNone`, the default, otherwise.
    ImagerLineKind imager = ImagerLineKind::kNone;
    std::array<char, kImagerLineBytesMax> imager_line{};  ///< The Imager's line, where `imager` names its kind; zeros otherwise.
    std::size_t imager_length = 0;                        ///< The bytes of `imager_line` that are the line, from `0`, the default.
  };

  /**
   * @brief Reads the file.
   * @return The state, and the stored hash or the Imager's line if the machine is claimed.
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
