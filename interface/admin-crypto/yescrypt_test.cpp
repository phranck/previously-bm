//
// yescrypt_test.cpp
//
// Tests the yescrypt check (interface/admin-crypto/yescrypt.hpp) against
// lines made with Raspberry Pi Imager's own code (src/dependencies/yescrypt
// and yescrypt_wrapper.c of rpi-imager v2.1.0) for known passwords, the
// lines it refuses, the workspace it needs and its yield, and Openwall's
// yescrypt as this build compiles it against the lines Openwall publishes
// (TESTS-OK of yescrypt 1.1.0).
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "core/text/text_bytes.hpp"
#include "interface/admin-crypto/yescrypt.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <yescrypt.h>

namespace {

using prvsly::BytesOfText;
using prvsly::TextOfBytes;
using prvsly::crypto::IsYescryptLine;
using prvsly::crypto::kYescryptAlignment;
using prvsly::crypto::kYescryptRegionBytes;
using prvsly::crypto::kYescryptWorkspaceBytes;
using prvsly::crypto::YescryptMatches;
using prvsly::test::Check;

constexpr const char *kName = "yescrypt";

/// The line Raspberry Pi Imager's code makes for `kGoodPassword` with the salt characters `Kq3/xT.9LmWz0aBd`.
constexpr std::string_view kGoodLine = "$y$jB5$93rAjU5JiY1HhRZSk2aEY/$1pFZhX1GqWYGsEELfV.EfjqBfYKOopxeDF0K9DWrwoB";

/// The password of `kGoodLine`.
constexpr std::string_view kGoodPassword = "a good password";

/// The line Raspberry Pi Imager's code makes for `kUtf8Password` with the salt characters `abcdefghijklmnop`.
constexpr std::string_view kUtf8Line = "$y$jB5$V7qMYJaNbVKOeh4PhtqPk/$41LuhnvgPdW4wzIO/siv09s1adaNtHQ/EBiZ86Gza.6";

/// The password of `kUtf8Line`, in UTF-8 as the Imager hashes it.
constexpr std::string_view kUtf8Password = "pässwörd€ünï";

/// How often the test's yield was called.
int g_yields = 0;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the yield is a plain function

/// The yield the tests pass: counts calls.
void CountYield() { ++g_yields; }

/// Whether a password matches a line, with a workspace of exactly the bytes the check asks for.
bool Matches(std::string_view password, std::string_view line, void (*yield)() = nullptr) {
  std::vector<std::uint8_t> workspace(kYescryptWorkspaceBytes);
  return YescryptMatches(BytesOfText(password), line, workspace, yield);
}

/// The line Openwall's yescrypt makes for a password and a setting, with memory of its own; `"<failed>"` if it refuses.
std::string OpenwallLine(std::string_view password, const std::string &setting) {
  std::array<std::uint8_t, prvsly::crypto::kYescryptLineBytesMax + 1> made{};
  yescrypt_local_t local{};
  if (yescrypt_init_local(&local) != 0) {
    return "<failed>";
  }
  const std::span<const std::uint8_t> bytes = BytesOfText(password);
  // yescrypt reads its setting up to a NUL, which a std::string's characters end with.
  const std::uint8_t *const line =
      yescrypt_r(nullptr, &local, bytes.data(), bytes.size(), BytesOfText(setting).data(), nullptr, made.data(), made.size());
  const bool freed = yescrypt_free_local(&local) == 0;
  if (line == nullptr || !freed) {
    return "<failed>";
  }
  const std::string_view text = TextOfBytes(made);
  return std::string{text.substr(0, text.find('\0'))};
}

void TestImagerLines() {
  Check(Matches(kGoodPassword, kGoodLine), kName, "the password of a line the Imager's code made matches it");
  Check(!Matches("a good passwore", kGoodLine), kName, "another password of the same length does not");
  Check(!Matches("", kGoodLine), kName, "a password of no bytes does not");
  Check(Matches(kUtf8Password, kUtf8Line), kName, "a password with umlauts and a euro sign matches its line");
  Check(!Matches(kGoodPassword, kUtf8Line), kName, "a password does not match another password's line");
  Check(Matches("correct horse", "$y$jB5$LdJMENpBABJJ3hIHjB1Bi.$I9Qf6tQXUOfTo3IT9kJ0F5x0MZVtUI.EKhr.CjhOlx5"), kName,
        "a line Openwall's yescrypt 1.1.0 made for the Imager's setting matches");
  std::string tampered{kGoodLine};
  tampered.back() = 'C';
  Check(!Matches(kGoodPassword, tampered), kName, "a line whose hash differs in its last character does not match");
}

void TestOpenwallVectors() {
  constexpr std::string_view kPassword = "pleaseletmein";
  const std::array<std::string, 7> lines{
      "$y$j4/$LdJMENpBA/$tHlkpTQ8V/eEnTVau1uW36T97LIXlfPrEzdeV5SE5K7",
      "$y$j//$LdJMENpBABJJ3hIHjB1B$U8a2MaK.yesqWySK8Owk6PWeWmp/XuagMbpP45q1/q1",
      "$y$j0/$LdJM$k7BXzSDuoGHW56SY3HxROCiA0gWRscZe2aA0q5oHPM0",
      "$y$j2..1$LdJME/$iLEt6kuTwHch6XdCxtTHfsQzYwWFmpUwgl6Ax8RH4d1",
      "$y$j1../$LdJMENpBABJJ3hIHjB1Bi.$L8OQFc8mxJPd7CpUFgkS7KqJM2I9jGXu3BdqX2D.647",
      "$y$j80$LdJMENpBABJJ3h2$ysXVVJwuaVlI1BWoEKt/Bz3WNDDmdOWz/8KTQaHL1cC",
      "$y$/3..2$LdJMENpB$tNczXFuNUd3HMqypStCRsEaL4e4KF7ZYLBe8Hbeg0B7",
  };
  bool all = true;
  for (const std::string &line : lines) {
    const bool same = OpenwallLine(kPassword, line) == line;
    if (!same) {
      std::printf("      differs: %s\n", line.c_str());
    }
    all = all && same;
  }
  Check(all, kName, "Openwall's yescrypt, as built here, makes seven of the lines Openwall publishes");
}

void TestRefusedLines() {
  Check(IsYescryptLine(kGoodLine) && IsYescryptLine(kUtf8Line), kName, "a line of the Imager's setting is taken");
  Check(!IsYescryptLine("$y$j9T$93rAjU5JiY1HhRZSk2aEY/$1pFZhX1GqWYGsEELfV.EfjqBfYKOopxeDF0K9DWrwoB"), kName,
        "a line of another cost is refused");
  Check(!IsYescryptLine("$y$jC5$93rAjU5JiY1HhRZSk2aEY/$1pFZhX1GqWYGsEELfV.EfjqBfYKOopxeDF0K9DWrwoB") &&
            !IsYescryptLine("$y$jB6$93rAjU5JiY1HhRZSk2aEY/$1pFZhX1GqWYGsEELfV.EfjqBfYKOopxeDF0K9DWrwoB"),
        kName, "a line of more memory is refused, by N or by r");
  Check(!IsYescryptLine("$y$jB5.7$93rAjU5JiY1HhRZSk2aEY/$1pFZhX1GqWYGsEELfV.EfjqBfYKOopxeDF0K9DWrwoB"), kName,
        "a line with more parameters behind its r is refused");
  Check(!Matches("pleaseletmein", "$y$jD5.7$LdJMENpBABJJ3hIHjB1Bi.$HboGM6qPrsK.StKYGt6KErmUYtioHreJd98oIugoNB6"), kName,
        "a line Openwall publishes for 64 MiB and more time is not computed");
  Check(!IsYescryptLine("$5$Kq3/xT.9Lm$HlofVmUzEHHq97ojYHZNEmlbJWNhADbhJr4tR2knO4B") &&
            !IsYescryptLine("$7$C6..../....SodiumChloride$kBGj9fHznVYFQMEn/qDCfrDevf9YDtcDdKvEqHJLV8D"),
        kName, "a sha256crypt line and an scrypt line are refused");
  Check(!IsYescryptLine("") && !IsYescryptLine("$y$jB5$") && !IsYescryptLine("$y$jB5$93rAjU5JiY1HhRZSk2aEY/") &&
            !IsYescryptLine("$y$jB5$$1pFZhX1GqWYGsEELfV.EfjqBfYKOopxeDF0K9DWrwoB"),
        kName, "an empty text, a setting alone, a line without a hash and a line without a salt are refused");
  Check(!IsYescryptLine("$y$jB5$93rAjU5JiY1HhRZSk2aEY/$1pFZhX1GqWYGsEELfV.EfjqBfYKOopxeDF0K9DWrwo") &&
            !IsYescryptLine("$y$jB5$93rAjU5JiY1HhRZSk2aEY/$1pFZhX1GqWYGsEELfV.EfjqBfYKOopxeDF0K9DWrwoBB"),
        kName, "a hash one character short or long is refused");
  Check(!IsYescryptLine("$y$jB5$93rAjU5JiY1HhRZSk2aEY/$1pFZhX1GqWYGsEELfV.EfjqBfYKOopxeDF0K9DWrw=B") &&
            !IsYescryptLine("$y$jB5$93rAjU5JiY1H RZSk2aEY/$1pFZhX1GqWYGsEELfV.EfjqBfYKOopxeDF0K9DWrwoB") &&
            !IsYescryptLine("$y$jB5$93rAjU5JiY1$HRZSk2aEY/$1pFZhX1GqWYGsEELfV.EfjqBfYKOopxeDF0K9DWrwoB"),
        kName, "a character outside crypt's alphabet, in the hash or the salt, is refused");
  const std::string hash{"$1pFZhX1GqWYGsEELfV.EfjqBfYKOopxeDF0K9DWrwoB"};
  const std::string longest = "$y$jB5$" + std::string(prvsly::crypto::kYescryptSaltCharsMax, '.') + hash;
  const std::string too_long = "$y$jB5$" + std::string(prvsly::crypto::kYescryptSaltCharsMax + 1, '.') + hash;
  Check(IsYescryptLine(longest) && longest.size() == prvsly::crypto::kYescryptLineBytesMax && !IsYescryptLine(too_long), kName,
        "a salt of 86 characters is taken and one of 87 refused");
  Check(!Matches(kGoodPassword, longest), kName, "a line with the longest salt is computed and does not match");
  Check(!Matches(kGoodPassword, "$y$jB5$93rAjU5JiY1HhRZSk2aEYz$1pFZhX1GqWYGsEELfV.EfjqBfYKOopxeDF0K9DWrwoB"), kName,
        "a salt that does not decode to whole bytes is refused");
}

void TestWorkspace() {
  Check(kYescryptRegionBytes == 16792640 && kYescryptWorkspaceBytes == kYescryptRegionBytes + 63, kName,
        "the check asks for 16792640 bytes and what aligning them takes");
  // One byte more than the check asks for, so the region can start at either of two addresses.
  std::vector<std::uint8_t> workspace(kYescryptWorkspaceBytes + 1);
  const std::span<std::uint8_t> whole{workspace};
  bool all = true;
  for (std::size_t skipped = 0; skipped < 2; ++skipped) {
    all = all && YescryptMatches(BytesOfText(kGoodPassword), kGoodLine, whole.subspan(skipped, kYescryptWorkspaceBytes), nullptr);
  }
  Check(all, kName, "a workspace of the bytes asked for holds the check wherever it starts");
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): an address as a number, to find an aligned one
  const std::size_t to_aligned = (kYescryptAlignment - (reinterpret_cast<std::uintptr_t>(workspace.data()) % kYescryptAlignment)) % kYescryptAlignment;
  Check(YescryptMatches(BytesOfText(kGoodPassword), kGoodLine, whole.subspan(to_aligned, kYescryptRegionBytes), nullptr), kName,
        "an aligned workspace of the region's bytes alone holds the check");
  Check(!YescryptMatches(BytesOfText(kGoodPassword), kGoodLine, whole.subspan(to_aligned, kYescryptRegionBytes - 1), nullptr), kName,
        "an aligned workspace one byte short is refused");
  Check(!YescryptMatches(BytesOfText(kGoodPassword), kGoodLine, whole.subspan(to_aligned + 1, kYescryptRegionBytes), nullptr), kName,
        "a workspace of the region's bytes that starts off the boundary is refused");
  Check(!YescryptMatches(BytesOfText(kGoodPassword), kGoodLine, std::span<std::uint8_t>{}, nullptr), kName, "no workspace is refused");
}

void TestYield() {
  g_yields = 0;
  Check(Matches(kGoodPassword, kGoodLine, CountYield), kName, "a check with a yield matches");
  // The Imager's setting fills its memory in 16384 steps and runs 5462 more over it, after some 340 of a prehash.
  constexpr int kYields = 21;
  Check(g_yields == kYields, kName, "a check yields every 1024 steps, 21 times in all");
  g_yields = 0;
  Check(!Matches(kGoodPassword, "$y$j9T$93rAjU5JiY1HhRZSk2aEY/$1pFZhX1GqWYGsEELfV.EfjqBfYKOopxeDF0K9DWrwoB", CountYield) && g_yields == 0, kName,
        "a refused line yields never");
}

}  // namespace

int main() {
  TestImagerLines();
  TestOpenwallVectors();
  TestRefusedLines();
  TestWorkspace();
  TestYield();
  return prvsly::test::Finish();
}
