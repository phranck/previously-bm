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
#include "interface/admin-crypto/sha256_crypt.hpp"
#include "interface/admin-crypto/yescrypt.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>

namespace prvsly::admin {

namespace {

// sha256crypt refuses a longer password than this, so every password the admin takes has to fit.
static_assert(kPasswordBytesMax <= crypto::kSha256CryptPasswordBytesMax);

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

std::size_t PasswordWorkspaceBytes(crypto::ScryptCost cost) {
  return std::max(crypto::ScryptWorkspaceBytes(cost), crypto::kYescryptWorkspaceBytes);
}

bool Acceptable(std::string_view typed) {
  const std::optional<std::size_t> code_points = CodePointsUpToLongest(typed);
  return code_points && *code_points >= kPasswordShortest;
}

Password::Reading Password::Read() {
  Reading reading;
  std::array<char, kPasswordLineBytesMax> line{};
  const FileRead read = m_pFile->Read(line);
  switch (read.state) {
    case FileState::kAbsent:
      return reading;
    case FileState::kUnreadable:
      reading.state = PasswordState::kLocked;
      return reading;
    case FileState::kPresent:
      break;
  }
  const std::string_view text = WithoutLineBlanks({line.data(), read.length});
  if (const std::optional<StoredHash> stored = ParseStoredHash(text, m_Cost)) {
    reading.state = PasswordState::kClaimed;
    reading.stored = *stored;
    return reading;
  }
  reading.imager = KindOfImagerLine(text);
  if (reading.imager == ImagerLineKind::kNone) {
    reading.state = PasswordState::kLocked;
    return reading;
  }
  reading.state = PasswordState::kClaimed;
  // KindOfImagerLine() takes no line longer than kImagerLineBytesMax.
  std::ranges::copy(text, reading.imager_line.begin());
  reading.imager_length = text.size();
  return reading;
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
  const std::string_view imager_line{reading.imager_line.data(), reading.imager_length};
  switch (reading.imager) {
    case ImagerLineKind::kYescrypt:
      return crypto::YescryptMatches(BytesOfText(offered), imager_line, m_Workspace, m_Yield);
    case ImagerLineKind::kSha256Crypt:
      return crypto::Sha256CryptMatches(BytesOfText(offered), imager_line, m_Yield);
    case ImagerLineKind::kNone:
      break;
  }
  std::array<std::uint8_t, kHashBytes> computed{};
  return Hash(offered, reading.stored.salt, computed) && crypto::SameBytes(computed, reading.stored.hash);
}

}  // namespace prvsly::admin
