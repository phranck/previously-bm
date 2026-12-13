/**
 * @file stored_hash_test.cpp
 * @brief Tests the line a password is kept in (`stored_hash.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-access/stored_hash.hpp"

#include <array>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::FormatStoredHash;
using prvsly::admin::ImagerLineKind;
using prvsly::admin::KindOfImagerLine;
using prvsly::admin::kPasswordLineBytesMax;
using prvsly::admin::ParseStoredHash;
using prvsly::admin::StoredHash;
using prvsly::admin::WithoutLineBlanks;
using prvsly::crypto::kScryptLeastCost;
using prvsly::test::Check;

constexpr const char *kName = "stored hash";

/// A line written by Python's `hashlib.scrypt` for a salt of bytes `0` to `15`.
constexpr std::string_view kPythonLine =
    "scrypt$16384$8$1$000102030405060708090a0b0c0d0e0f$f7cd1f898d6610ebef140334a6cc4353b7f403c284d5248bf7ee8ee1c1e78574";

void TestParse() {
  const std::optional<StoredHash> stored = ParseStoredHash(kPythonLine);
  Check(stored.has_value(), kName, "the line Python writes is read");
  Check(stored && stored->salt.at(0) == 0x00 && stored->salt.at(15) == 0x0f && stored->hash.at(0) == 0xf7 && stored->hash.at(31) == 0x74, kName,
        "its salt and hash are the bytes of the hex");
  Check(ParseStoredHash(std::string(kPythonLine) + "\n").has_value() && ParseStoredHash(std::string("  \t") + std::string(kPythonLine) + " \r\n").has_value(), kName,
        "blanks and a line end around the line are left out");
}

void TestRefuse() {
  const std::string base(kPythonLine);
  Check(!ParseStoredHash("") && !ParseStoredHash("\n") && !ParseStoredHash("whatever somebody put here"), kName, "an empty line and a foreign one are refused");
  Check(!ParseStoredHash("bcrypt" + base.substr(6)), kName, "another kind of hash is refused");
  Check(!ParseStoredHash("scrypt$32768$8$1" + base.substr(base.find("$0001"))) && !ParseStoredHash("scrypt$16384$16$1" + base.substr(base.find("$0001"))) &&
            !ParseStoredHash("scrypt$16384$8$2" + base.substr(base.find("$0001"))) && !ParseStoredHash("scrypt$1073741824$8$1" + base.substr(base.find("$0001"))),
        kName, "a cost that is not this build's is refused, a huge one too");
  Check(!ParseStoredHash(base.substr(0, base.size() - 1)) && !ParseStoredHash(base + "0"), kName, "a hash one digit short or long is refused");
  Check(!ParseStoredHash("scrypt$16384$8$1$0001$" + base.substr(base.rfind('$') + 1)), kName, "a short salt is refused");
  std::string upper = base;
  upper.back() = 'F';
  upper.at(upper.size() - 2) = 'F';
  Check(!ParseStoredHash(upper), kName, "upper-case hex is refused");
  Check(!ParseStoredHash(base + "$00") && !ParseStoredHash(base.substr(base.find('$') + 1)) && !ParseStoredHash(base.substr(0, base.rfind('$'))), kName,
        "a line with a field too many or too few is refused");
  Check(!ParseStoredHash("scrypt$16384$ 8$1" + base.substr(base.find("$0001"))) && !ParseStoredHash("scrypt$16384$+8$1" + base.substr(base.find("$0001"))), kName,
        "a number with a blank or a sign is refused");
}

void TestFormat() {
  const std::optional<StoredHash> stored = ParseStoredHash(kPythonLine);
  std::array<char, kPasswordLineBytesMax> out{};
  const std::size_t length = stored ? FormatStoredHash(*stored, out) : 0;
  Check(std::string_view(out.data(), length) == kPythonLine, kName, "a stored hash is written as the line Python writes, byte for byte");
  std::array<char, 8> small{};
  Check(stored && FormatStoredHash(*stored, small) == 0, kName, "a line that does not fit is not written");
  std::array<char, kPythonLine.size() - 1> narrow{};
  Check(stored && FormatStoredHash(*stored, narrow) == 0, kName, "a buffer one byte short takes nothing");
}

/// How a line at `kScryptLeastCost` begins: the kind, then its N, r and p.
constexpr std::string_view kLeastCostStart = "scrypt$2$1$1$";

void TestCost() {
  const std::optional<StoredHash> stored = ParseStoredHash(kPythonLine);
  std::array<char, kPasswordLineBytesMax> out{};
  const std::size_t length = stored ? FormatStoredHash(*stored, out, kScryptLeastCost) : 0;
  const std::string_view line(out.data(), length);
  Check(line.starts_with(kLeastCostStart), kName, "a hash made at another cost is written with that cost");
  Check(ParseStoredHash(line, kScryptLeastCost).has_value() && !ParseStoredHash(line), kName, "and is read at that cost and at no other");
  Check(!ParseStoredHash(kPythonLine, kScryptLeastCost), kName, "a line at the shipped cost is refused where another cost is checked");
}

void TestImagerLines() {
  constexpr std::string_view kYescryptLine = "$y$jB5$93rAjU5JiY1HhRZSk2aEY/$1pFZhX1GqWYGsEELfV.EfjqBfYKOopxeDF0K9DWrwoB";
  constexpr std::string_view kSha256CryptLine = "$5$Kq3/xT.9Lm$HlofVmUzEHHq97ojYHZNEmlbJWNhADbhJr4tR2knO4B";
  Check(KindOfImagerLine(kYescryptLine) == ImagerLineKind::kYescrypt, kName, "the Imager's yescrypt line is one of its kind");
  Check(KindOfImagerLine(kSha256CryptLine) == ImagerLineKind::kSha256Crypt, kName, "the Imager's sha256crypt line is one of its kind");
  Check(!ParseStoredHash(kYescryptLine) && !ParseStoredHash(kSha256CryptLine), kName, "neither is an scrypt line");
  Check(KindOfImagerLine(kPythonLine) == ImagerLineKind::kNone && KindOfImagerLine("") == ImagerLineKind::kNone &&
            KindOfImagerLine("whatever somebody put here") == ImagerLineKind::kNone,
        kName, "an scrypt line, an empty text and a foreign one are no line of the Imager");
  Check(KindOfImagerLine("$y$j9T$93rAjU5JiY1HhRZSk2aEY/$1pFZhX1GqWYGsEELfV.EfjqBfYKOopxeDF0K9DWrwoB") == ImagerLineKind::kNone &&
            KindOfImagerLine("$y$jD5$93rAjU5JiY1HhRZSk2aEY/$1pFZhX1GqWYGsEELfV.EfjqBfYKOopxeDF0K9DWrwoB") == ImagerLineKind::kNone &&
            KindOfImagerLine("$5$rounds=999999999$Kq3/xT.9Lm$HlofVmUzEHHq97ojYHZNEmlbJWNhADbhJr4tR2knO4B") == ImagerLineKind::kNone,
        kName, "a line that asks for another cost is none, a huge one too");
  Check(KindOfImagerLine("!") == ImagerLineKind::kNone && KindOfImagerLine("*") == ImagerLineKind::kNone &&
            KindOfImagerLine("$6$Kq3/xT.9Lm$HlofVmUzEHHq97ojYHZNEmlbJWNhADbhJr4tR2knO4B") == ImagerLineKind::kNone &&
            KindOfImagerLine("$1$Kq3/xT.9$HlofVmUzEHHq97ojYHZNE.") == ImagerLineKind::kNone,
        kName, "a locked password and a line of another hash are none");
  const std::string with_blanks = "  \t" + std::string(kYescryptLine) + " \r\n";
  Check(KindOfImagerLine(with_blanks) == ImagerLineKind::kNone && WithoutLineBlanks(with_blanks) == kYescryptLine &&
            KindOfImagerLine(WithoutLineBlanks(with_blanks)) == ImagerLineKind::kYescrypt,
        kName, "a line is taken once the blanks and the line end around it are left out");
}

}  // namespace

int main() {
  TestParse();
  TestRefuse();
  TestFormat();
  TestCost();
  TestImagerLines();
  return prvsly::test::Finish();
}
