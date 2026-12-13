/**
 * @file stored_hash.cpp
 * @brief The password line: see `stored_hash.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-access/stored_hash.hpp"

#include "core/memory/span_at.hpp"
#include "core/numbers/whole_number.hpp"
#include "core/text/hex_text.hpp"
#include "core/text/span_writer.hpp"
#include "core/text/trim.hpp"
#include "interface/admin-crypto/scrypt.hpp"
#include "interface/admin-crypto/sha256_crypt.hpp"
#include "interface/admin-crypto/yescrypt.hpp"

namespace prvsly::admin {

namespace {

constexpr std::string_view kKind = "scrypt";            ///< The first field: the kind of hash.
constexpr char kSeparator = '$';                         ///< Between the six fields.
constexpr std::string_view kLineBlanks = " \t\r\n";      ///< What is left out around a line.
constexpr std::size_t kFieldCount = 6;                   ///< Kind, N, r, p, salt and hash.
constexpr std::size_t kFieldKind = 0;                    ///< The place of the kind.
constexpr std::size_t kFieldN = 1;                       ///< The place of N.
constexpr std::size_t kFieldR = 2;                       ///< The place of r.
constexpr std::size_t kFieldP = 3;                       ///< The place of p.
constexpr std::size_t kFieldSalt = 4;                    ///< The place of the salt.
constexpr std::size_t kFieldHash = 5;                    ///< The place of the hash.
constexpr std::size_t kHexPerByte = 2;                   ///< Hex digits that make one byte.

/**
 * @brief Cuts a line into its fields.
 * @param line The line without blanks around it.
 * @return The six fields, or `std::nullopt` for a line with fewer or more.
 */
std::optional<std::array<std::string_view, kFieldCount>> SplitFields(std::string_view line) {
  std::array<std::string_view, kFieldCount> fields{};
  for (std::size_t index = 0; index + 1 < kFieldCount; ++index) {
    const std::size_t end = line.find(kSeparator);
    if (end == std::string_view::npos) {
      return std::nullopt;
    }
    At(std::span<std::string_view>{fields}, index) = line.substr(0, end);
    line.remove_prefix(end + 1);
  }
  if (line.find(kSeparator) != std::string_view::npos) {
    return std::nullopt;
  }
  At(std::span<std::string_view>{fields}, kFieldCount - 1) = line;
  return fields;
}

/**
 * @brief Whether a field is a number.
 * @param field A field of the line.
 * @param expected The number it must be.
 * @return `true` if the field is all decimal digits and equals @p expected.
 */
bool IsNumber(std::string_view field, std::uint32_t expected) {
  return WholeNumber<std::uint32_t>(field) == expected;
}

}  // namespace

std::optional<StoredHash> ParseStoredHash(std::string_view line, crypto::ScryptCost cost) {
  const std::optional<std::array<std::string_view, kFieldCount>> fields = SplitFields(WithoutLineBlanks(line));
  if (!fields || fields->at(kFieldKind) != kKind || !IsNumber(fields->at(kFieldN), cost.n) || !IsNumber(fields->at(kFieldR), cost.r) ||
      !IsNumber(fields->at(kFieldP), cost.p)) {
    return std::nullopt;
  }
  StoredHash stored;
  if (!ReadHex(fields->at(kFieldSalt), stored.salt) || !ReadHex(fields->at(kFieldHash), stored.hash)) {
    return std::nullopt;
  }
  return stored;
}

std::string_view WithoutLineBlanks(std::string_view line) { return TrimmedText(line, kLineBlanks); }

ImagerLineKind KindOfImagerLine(std::string_view line) {
  static_assert(crypto::kSha256CryptLineBytesMax <= kImagerLineBytesMax, "kImagerLineBytesMax holds the longer of the two kinds");
  if (crypto::IsYescryptLine(line)) {
    return ImagerLineKind::kYescrypt;
  }
  if (crypto::IsSha256CryptLine(line)) {
    return ImagerLineKind::kSha256Crypt;
  }
  return ImagerLineKind::kNone;
}

std::size_t FormatStoredHash(const StoredHash &stored, std::span<char> out, crypto::ScryptCost cost) {
  std::array<char, kSaltBytes * kHexPerByte> salt_text{};
  std::array<char, kHashBytes * kHexPerByte> hash_text{};
  if (!WriteHex(stored.salt, salt_text) || !WriteHex(stored.hash, hash_text)) {
    return 0;
  }
  SpanWriter writer(out);
  writer.Append(kKind);
  for (const std::uint32_t number : {cost.n, cost.r, cost.p}) {
    writer.Append(std::string_view{&kSeparator, 1});
    writer.AppendUnsigned(number);
  }
  writer.Append(std::string_view{&kSeparator, 1});
  writer.Append({salt_text.data(), salt_text.size()});
  writer.Append(std::string_view{&kSeparator, 1});
  writer.Append({hash_text.data(), hash_text.size()});
  return writer.Failed() ? 0 : writer.Written().size();
}

}  // namespace prvsly::admin
