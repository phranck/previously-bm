//
// sha256_crypt_test.cpp
//
// Tests the sha256crypt check (interface/admin-crypto/sha256_crypt.hpp)
// against the specification's vector without rounds, against lines made with
// Raspberry Pi Imager's own code (src/dependencies/sha256crypt of rpi-imager
// v2.1.0) and with OpenSSL 4.1.0 (openssl passwd -5), which agree, for
// passwords and salts of the lengths the algorithm treats differently, and
// the lines it refuses.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "core/text/text_bytes.hpp"
#include "interface/admin-crypto/sha256_crypt.hpp"

#include <cstddef>
#include <string>
#include <string_view>

namespace {

using prvsly::BytesOfText;
using prvsly::crypto::IsSha256CryptLine;
using prvsly::crypto::Sha256CryptMatches;
using prvsly::test::Check;

constexpr const char *kName = "sha256crypt";

/// The line of `kGoodPassword` with the salt `Kq3/xT.9Lm`, ten characters as the Imager draws them.
constexpr std::string_view kGoodLine = "$5$Kq3/xT.9Lm$HlofVmUzEHHq97ojYHZNEmlbJWNhADbhJr4tR2knO4B";

/// The password of `kGoodLine`.
constexpr std::string_view kGoodPassword = "a good password";

/// How often the test's yield was called.
int g_yields = 0;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the yield is a plain function

/// The yield the tests pass: counts calls.
void CountYield() { ++g_yields; }

/// Whether a password matches a line.
bool Matches(std::string_view password, std::string_view line, void (*yield)() = nullptr) {
  return Sha256CryptMatches(BytesOfText(password), line, yield);
}

void TestLines() {
  Check(Matches("Hello world!", "$5$saltstring$5B8vYYiY.CVt1RlTTf8KbXBH3hsxY/GNooZaBBGWEc5"), kName,
        "the specification's vector without rounds matches");
  Check(Matches(kGoodPassword, kGoodLine), kName, "the password of a line the Imager's code made matches it");
  Check(!Matches("a good passwore", kGoodLine), kName, "another password of the same length does not");
  Check(!Matches("", kGoodLine), kName, "a password of no bytes does not");
  Check(Matches("pässwörd€ünï", "$5$abcdefghij$gBdq9r./MnDVZnOlIPVu0zYAp4Cc7ll54/zz50iWovD"), kName,
        "a password with umlauts and a euro sign matches its line");
  Check(Matches("a", "$5$x$85aGabM7xSEYcp0wkefjwtqWAYi1Rrq3b01Gtllmmh7"), kName, "a password and a salt of one character match their line");
  Check(Matches("0123456789abcdef0123456789abcdef", "$5$sixteencharsalt.$C1WKJolgICU6.RYq20.mebhiPiMGpiozEAQ3n0nXgD9"), kName,
        "a password of 32 bytes, one digest long, with a salt of 16 characters matches its line");
  Check(Matches("0123456789abcdef0123456789abcdef0", "$5$AB$qv1cr3nY6xB6xXGYYCHJ2mcRLnFHi7hnYvMrvFGull9"), kName,
        "a password of 33 bytes matches its line");
  Check(Matches("the quick brown fox jumps over the lazy dog and keeps on running for well over sixty-four bytes",
                "$5$./09AZaz$4xa4rrpy8AqIwX1dNZ3W73uSUlLz68Q293BJtk6oL/C"),
        kName, "a password of 95 bytes matches its line");
  std::string tampered{kGoodLine};
  tampered.back() = 'C';
  Check(!Matches(kGoodPassword, tampered), kName, "a line whose hash differs in its last character does not match");
}

void TestRefusedLines() {
  Check(IsSha256CryptLine(kGoodLine), kName, "a line without rounds is taken");
  Check(!IsSha256CryptLine("$5$rounds=5000$Kq3/xT.9Lm$HlofVmUzEHHq97ojYHZNEmlbJWNhADbhJr4tR2knO4B") &&
            !IsSha256CryptLine("$5$rounds=999999999$Kq3/xT.9Lm$HlofVmUzEHHq97ojYHZNEmlbJWNhADbhJr4tR2knO4B"),
        kName, "a line that names its rounds is refused, the default as much as a billion");
  Check(!IsSha256CryptLine("$6$Kq3/xT.9Lm$HlofVmUzEHHq97ojYHZNEmlbJWNhADbhJr4tR2knO4B") &&
            !IsSha256CryptLine("$y$jB5$93rAjU5JiY1HhRZSk2aEY/$1pFZhX1GqWYGsEELfV.EfjqBfYKOopxeDF0K9DWrwoB"),
        kName, "a sha512crypt setting and a yescrypt line are refused");
  Check(!IsSha256CryptLine("") && !IsSha256CryptLine("$5$") && !IsSha256CryptLine("$5$Kq3/xT.9Lm") &&
            !IsSha256CryptLine("$5$$HlofVmUzEHHq97ojYHZNEmlbJWNhADbhJr4tR2knO4B"),
        kName, "an empty text, a setting alone, a line without a hash and a line without a salt are refused");
  Check(!IsSha256CryptLine("$5$Kq3/xT.9Lm$HlofVmUzEHHq97ojYHZNEmlbJWNhADbhJr4tR2knO4") &&
            !IsSha256CryptLine("$5$Kq3/xT.9Lm$HlofVmUzEHHq97ojYHZNEmlbJWNhADbhJr4tR2knO4BB"),
        kName, "a hash one character short or long is refused");
  Check(!IsSha256CryptLine("$5$Kq3/xT.9Lm$HlofVmUzEHHq97ojYHZNEmlbJWNhADbhJr4tR2kn=4B") &&
            !IsSha256CryptLine("$5$Kq3 xT.9Lm$HlofVmUzEHHq97ojYHZNEmlbJWNhADbhJr4tR2knO4B"),
        kName, "a character outside crypt's alphabet, in the hash or the salt, is refused");
  Check(IsSha256CryptLine("$5$sixteencharsalt.$C1WKJolgICU6.RYq20.mebhiPiMGpiozEAQ3n0nXgD9") &&
            !IsSha256CryptLine("$5$seventeencharsalt$C1WKJolgICU6.RYq20.mebhiPiMGpiozEAQ3n0nXgD9"),
        kName, "a salt of 16 characters is taken and one of 17 refused");
  const std::string longest(prvsly::crypto::kSha256CryptPasswordBytesMax, 'x');
  const std::string too_long(prvsly::crypto::kSha256CryptPasswordBytesMax + 1, 'x');
  Check(Matches(longest, "$5$Kq3/xT.9Lm$SMXR.lSqvOzurYMxPrxQq5vf5tUMGjmH8t9lQVgoYVD"), kName, "a password of 512 bytes matches the line the Imager's code made for it");
  Check(!Matches(too_long, kGoodLine), kName, "a password of 513 bytes is refused");
}

void TestYield() {
  g_yields = 0;
  constexpr int kYields = 5;
  Check(Matches(kGoodPassword, kGoodLine, CountYield) && g_yields == kYields, kName, "a check yields every 1000 rounds, 5 times in all");
  g_yields = 0;
  Check(!Matches(kGoodPassword, "$5$rounds=5000$Kq3/xT.9Lm$HlofVmUzEHHq97ojYHZNEmlbJWNhADbhJr4tR2knO4B", CountYield) && g_yields == 0, kName,
        "a refused line yields never");
}

}  // namespace

int main() {
  TestLines();
  TestRefusedLines();
  TestYield();
  return prvsly::test::Finish();
}
