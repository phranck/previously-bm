/**
 * @file password.cpp
 * @brief The admin's password: see `password.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-access/password.hpp"

#include "core/text/text_bytes.hpp"
#include "core/text/utf8.hpp"
#include "interface/admin-crypto/same_bytes.hpp"

#include <array>
#include <cstddef>
#include <optional>

namespace prvsly::admin {

namespace {

/**
 * @brief How many code points a text has, if it may be hashed at all.
 * @param typed Any text.
 * @return Its code points, from `0` to `kPasswordLongest`; `std::nullopt` for text that is not UTF-8 or longer than that.
 */
std::optional<std::size_t> CodePointsUpToLongest(std::string_view typed) {
  std::size_t code_points = 0;
  while (!typed.empty()) {
    const Utf8Step step = NextCodePoint(typed);
    if (IsMalformed(step) || ++code_points > kPasswordLongest) {
      return std::nullopt;
    }
    typed.remove_prefix(step.bytes);
  }
  return code_points;
}

}  // namespace

bool Acceptable(std::string_view typed) {
  const std::optional<std::size_t> code_points = CodePointsUpToLongest(typed);
  return code_points && *code_points >= kPasswordShortest;
}

Password::Reading Password::Read() {
  std::array<char, kPasswordLineBytesMax> line{};
  const FileRead read = m_pFile->Read(line);
  switch (read.state) {
    case FileState::kAbsent:
      return {};
    case FileState::kUnreadable:
      return {.state = PasswordState::kLocked, .stored = {}};
    case FileState::kPresent:
      break;
  }
  const std::optional<StoredHash> stored = ParseStoredHash({line.data(), read.length}, m_Cost);
  if (!stored) {
    return {.state = PasswordState::kLocked, .stored = {}};
  }
  return {.state = PasswordState::kClaimed, .stored = *stored};
}

bool Password::Hash(std::string_view password, std::span<const std::uint8_t, kSaltBytes> salt, std::span<std::uint8_t, kHashBytes> hash) {
  return crypto::Scrypt(BytesOfText(password), salt, m_Cost, m_Workspace, hash, m_Yield);
}

PasswordState Password::State() { return Read().state; }

bool Password::Set(std::string_view typed, std::span<const std::uint8_t, kSaltBytes> salt) { return Acceptable(typed) && Store(typed, salt); }

bool Password::Store(std::string_view typed, std::span<const std::uint8_t, kSaltBytes> salt) {
  StoredHash stored;
  std::copy(salt.begin(), salt.end(), stored.salt.begin());
  if (!Hash(typed, stored.salt, stored.hash)) {
    return false;
  }
  std::array<char, kPasswordLineBytesMax> line{};
  const std::size_t length = FormatStoredHash(stored, line, m_Cost);
  return length != 0 && m_pFile->Replace({line.data(), length});
}

bool Password::Matches(std::string_view offered) {
  const Reading reading = Read();
  if (reading.state != PasswordState::kClaimed || offered.empty()) {
    return false;
  }
  std::array<std::uint8_t, kHashBytes> computed{};
  return Hash(offered, reading.stored.salt, computed) && crypto::SameBytes(computed, reading.stored.hash);
}

}  // namespace prvsly::admin
