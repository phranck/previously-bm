/**
 * @file password_test.cpp
 * @brief Tests who may change something: the stored password (`password.hpp`).
 *
 * The cases that matter are the negative ones: a password that accepts the
 * right value is easy; what has to hold is that it accepts nothing else, that
 * a machine with no password refuses rather than waves things through, and
 * that a file nobody can read locks the machine rather than handing it over.
 * They are the cases of the Python service's `test_password.py`, with the
 * unreadable file changed to lock the machine, and with the lines Python
 * itself writes. The lines of Raspberry Pi Imager are made with the Imager's
 * own code (rpi-imager v2.1.0) for the same passwords.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-access/memory_password_file.hpp"
#include "interface/admin-access/password.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::admin::Acceptable;
using prvsly::admin::kPasswordLongest;
using prvsly::admin::kPasswordShortest;
using prvsly::admin::kSaltBytes;
using prvsly::admin::MemoryPasswordFile;
using prvsly::admin::Password;
using prvsly::admin::PasswordState;
using prvsly::crypto::kScryptLeastCost;
using prvsly::test::Check;

constexpr const char *kName = "password";

/// A line written by Python's `hashlib.scrypt` for "a good password" and a salt of bytes `0` to `15`.
constexpr std::string_view kPythonLine =
    "scrypt$16384$8$1$000102030405060708090a0b0c0d0e0f$f7cd1f898d6610ebef140334a6cc4353b7f403c284d5248bf7ee8ee1c1e78574";

/// A line written by Python for "pässwörd€ünï" and a salt of bytes `16` to `31`.
constexpr std::string_view kPythonUnicodeLine =
    "scrypt$16384$8$1$101112131415161718191a1b1c1d1e1f$b714af251a250ef0c0d5d3f83549967e1b4011f627803619c164cbe451fd585b";

/// The yescrypt line Raspberry Pi Imager's code makes for "a good password".
constexpr std::string_view kImagerLine = "$y$jB5$93rAjU5JiY1HhRZSk2aEY/$1pFZhX1GqWYGsEELfV.EfjqBfYKOopxeDF0K9DWrwoB";

/// The sha256crypt line Raspberry Pi Imager's code makes for "a good password".
constexpr std::string_view kOldImagerLine = "$5$Kq3/xT.9Lm$HlofVmUzEHHq97ojYHZNEmlbJWNhADbhJr4tR2knO4B";

/// How often the yield was called.
int g_yields = 0;

/// The yield the tests pass: counts calls.
void CountYield() { ++g_yields; }

/// A salt of `kSaltBytes` bytes counting up from a first byte.
std::array<std::uint8_t, kSaltBytes> SaltFrom(std::uint8_t first) {
  std::array<std::uint8_t, kSaltBytes> salt{};
  for (std::size_t index = 0; index < salt.size(); ++index) {
    salt.at(index) = static_cast<std::uint8_t>(first + index);
  }
  return salt;
}

/// The working memory every test password uses.
std::vector<std::uint8_t> &Workspace() {
  static std::vector<std::uint8_t> workspace(prvsly::admin::PasswordWorkspaceBytes());
  return workspace;
}

constexpr std::string_view kGood = "a good password";

void TestUnclaimed() {
  MemoryPasswordFile file;
  Password password(file, Workspace(), nullptr);
  Check(password.State() == PasswordState::kUnclaimed, kName, "a machine with no file is unclaimed");
  Check(!password.Matches("anything at all") && !password.Matches(""), kName, "nothing is the password until one is set");
}

void TestSetAndMatch() {
  MemoryPasswordFile file;
  Password password(file, Workspace(), nullptr);
  const auto salt = SaltFrom(0);
  Check(password.Set(kGood, salt), kName, "a good password is set");
  Check(password.State() == PasswordState::kClaimed && password.Matches(kGood), kName, "what was set is what matches");
  Check(!password.Matches("") && !password.Matches("a good passwore") && !password.Matches("a good passwor") && !password.Matches("a good passwords") &&
            !password.Matches("A good password"),
        kName, "nothing else matches: empty, one letter off, a prefix, longer, another case");
  Check(file.Content().starts_with("scrypt$") && file.Content().find(kGood) == std::string_view::npos, kName, "the file holds a hash and not the password");
  Check(password.Set("the second one", salt) && !password.Matches(kGood) && password.Matches("the second one"), kName, "a new password replaces the old one");
}

void TestSalt() {
  MemoryPasswordFile one;
  MemoryPasswordFile other;
  Password first(one, Workspace(), nullptr);
  Password second(other, Workspace(), nullptr);
  Check(first.Set(kGood, SaltFrom(0)) && second.Set(kGood, SaltFrom(1)) && one.Content() != other.Content(), kName,
        "two machines with the same password and different salts keep different hashes");
}

void TestNotAPassword() {
  Check(!Acceptable("") && !Acceptable("short") && !Acceptable(std::string(kPasswordShortest - 1, 'x')), kName, "too short a text is no password");
  Check(Acceptable(std::string(kPasswordShortest, 'x')) && Acceptable(std::string(kPasswordLongest, 'x')), kName, "the shortest and the longest are");
  Check(!Acceptable(std::string(kPasswordLongest + 1, 'x')), kName, "a text past the longest is none, since a body must not ask for a megabyte to be hashed");
  std::string eight_letters;
  for (std::size_t index = 0; index < kPasswordShortest; ++index) {
    eight_letters += "\xc3\xa4";
  }
  std::string many_wide;
  for (std::size_t index = 0; index < kPasswordLongest; ++index) {
    many_wide += "\xf0\x9f\x98\x80";
  }
  Check(Acceptable(eight_letters) && Acceptable(many_wide) && !Acceptable(many_wide + "\xf0\x9f\x98\x80"), kName, "the length is counted in code points, not bytes");
  Check(!Acceptable("abcdefg\xff") && !Acceptable("abcdefgh\xc3"), kName, "text that is not UTF-8 is no password");
  MemoryPasswordFile file;
  Password password(file, Workspace(), nullptr);
  const auto salt = SaltFrom(0);
  Check(!password.Set("short", salt) && !password.Set(std::string(kPasswordLongest + 1, 'x'), salt) && password.State() == PasswordState::kUnclaimed, kName,
        "a refused password writes nothing");
}

void TestLocked() {
  MemoryPasswordFile file;
  Password password(file, Workspace(), nullptr);
  file.Put("");
  Check(password.State() == PasswordState::kLocked && !password.Matches(""), kName, "a file that says nothing locks the machine");
  file.Put("whatever somebody put here");
  Check(password.State() == PasswordState::kLocked && !password.Matches("whatever somebody put here"), kName, "a file written by something else locks it and matches nothing");
  file.Put("scrypt$1073741824$8$1$000102030405060708090a0b0c0d0e0f$f7cd1f898d6610ebef140334a6cc4353b7f403c284d5248bf7ee8ee1c1e78574");
  Check(password.State() == PasswordState::kLocked && !password.Matches(kGood), kName, "a line that asks for a huge cost locks it");
  file.Put(kPythonLine);
  file.SetUnreadable(true);
  Check(password.State() == PasswordState::kLocked && !password.Matches(kGood), kName, "a file that cannot be read locks it, since an unclaimed machine gives itself to anybody");
  file.SetUnreadable(false);
  Check(password.State() == PasswordState::kClaimed && password.Matches(kGood), kName, "and reading it again claims it again");
}

void TestFileGone() {
  MemoryPasswordFile file;
  Password password(file, Workspace(), nullptr);
  Check(password.Set(kGood, SaltFrom(0)), kName, "a password is set");
  file.Remove();
  Check(password.State() == PasswordState::kUnclaimed && !password.Matches(kGood), kName, "removing the file unclaims the machine at once");
}

void TestReplaceFails() {
  MemoryPasswordFile file;
  Password password(file, Workspace(), nullptr);
  Check(password.Set(kGood, SaltFrom(0)), kName, "a password is set");
  file.SetFailingToReplace(true);
  Check(!password.Set("the second one", SaltFrom(1)) && password.Matches(kGood), kName, "a file that cannot be replaced keeps the old password");
}

void TestPythonLines() {
  MemoryPasswordFile file;
  Password password(file, Workspace(), nullptr);
  file.Put(kPythonLine);
  Check(password.State() == PasswordState::kClaimed && password.Matches(kGood) && !password.Matches("a good passwore"), kName, "the line Python writes verifies here");
  file.Put(std::string(kPythonLine) + "\n");
  Check(password.Matches(kGood), kName, "with the line end Python writes after it");
  file.Remove();
  Check(password.Set(kGood, SaltFrom(0)) && file.Content() == kPythonLine, kName, "the line written here is the one Python writes, byte for byte");
  file.Put(kPythonUnicodeLine);
  Check(password.Matches("pässwörd€ünï"), kName, "a password with non-ASCII characters hashes as Python hashes it");
  file.Remove();
  Check(password.Set("pässwörd€ünï", SaltFrom(16)) && file.Content() == kPythonUnicodeLine, kName, "and is written as Python writes it");
}

void TestWorkspace() {
  MemoryPasswordFile file;
  std::vector<std::uint8_t> small(prvsly::crypto::ScryptWorkspaceBytes({}) - 1);
  Password password(file, small, nullptr);
  Check(!password.Set(kGood, SaltFrom(0)) && password.State() == PasswordState::kUnclaimed, kName, "without room for the hash a password is not set");
  file.Put(kPythonLine);
  Check(!password.Matches(kGood), kName, "and none matches");
  g_yields = 0;
  Password working(file, Workspace(), CountYield);
  Check(working.Matches(kGood) && g_yields > 0, kName, "a check hands the processor back while it works");
}

void TestCost() {
  MemoryPasswordFile file;
  std::vector<std::uint8_t> workspace(prvsly::crypto::ScryptWorkspaceBytes(kScryptLeastCost));
  Password cheap(file, workspace, nullptr, kScryptLeastCost);
  Check(cheap.Set(kGood, SaltFrom(0)) && cheap.Matches(kGood) && !cheap.Matches("a good passwore"), kName,
        "a password set at another cost matches at that cost, and nothing else does");
  Password shipped(file, Workspace(), nullptr);
  Check(shipped.State() == PasswordState::kLocked && !shipped.Matches(kGood), kName, "its line locks a machine that checks at the shipped cost");
  file.Put(kPythonLine);
  Check(cheap.State() == PasswordState::kLocked && !cheap.Matches(kGood), kName, "and a line at the shipped cost locks one that checks at another cost");
}

void TestImagerLines() {
  MemoryPasswordFile file;
  Password password(file, Workspace(), nullptr);
  file.Put(kImagerLine);
  Check(password.State() == PasswordState::kClaimed && password.Matches(kGood), kName, "the Imager's yescrypt line claims the machine, and its password matches");
  Check(!password.Matches("") && !password.Matches("a good passwore") && !password.Matches("a good passwor") && !password.Matches("A good password"), kName,
        "nothing else matches it: empty, one letter off, a prefix, another case");
  file.Put(std::string(kImagerLine) + "\n");
  Check(password.Matches(kGood), kName, "with a line end after it too");
  file.Put(kOldImagerLine);
  Check(password.State() == PasswordState::kClaimed && password.Matches(kGood) && !password.Matches("a good passwore") && !password.Matches(""), kName,
        "the Imager's sha256crypt line claims the machine, and its password alone matches");
  file.Put("$y$jB5$V7qMYJaNbVKOeh4PhtqPk/$41LuhnvgPdW4wzIO/siv09s1adaNtHQ/EBiZ86Gza.6");
  Check(password.Matches("pässwörd€ünï") && !password.Matches(kGood), kName, "a password with non-ASCII characters matches the line the Imager made of it");
  file.Put("$y$jB5$93rAjU5JiY1HhRZSk2aEY/$1pFZhX1");
  Check(password.State() == PasswordState::kLocked && !password.Matches(kGood), kName, "a line of the Imager cut short locks the machine");
  file.Put("$y$jD5$93rAjU5JiY1HhRZSk2aEY/$1pFZhX1GqWYGsEELfV.EfjqBfYKOopxeDF0K9DWrwoB");
  Check(password.State() == PasswordState::kLocked && !password.Matches(kGood), kName, "a yescrypt line that asks for 64 MiB locks it");
  file.Put("$5$rounds=999999999$Kq3/xT.9Lm$HlofVmUzEHHq97ojYHZNEmlbJWNhADbhJr4tR2knO4B");
  Check(password.State() == PasswordState::kLocked && !password.Matches(kGood), kName, "a sha256crypt line that asks for a billion rounds locks it");
  file.Put(kImagerLine);
  Check(password.Set("the second one", SaltFrom(0)) && file.Content().starts_with("scrypt$") && password.Matches("the second one") && !password.Matches(kGood), kName,
        "a new password replaces the Imager's line with an scrypt line");
}

void TestImagerLineWorkspace() {
  MemoryPasswordFile file;
  file.Put(kImagerLine);
  std::vector<std::uint8_t> scrypt_only(prvsly::crypto::ScryptWorkspaceBytes({}));
  Password small(file, scrypt_only, nullptr);
  Check(small.State() == PasswordState::kClaimed && !small.Matches(kGood), kName, "without room for yescrypt the Imager's line stays and matches nothing");
  g_yields = 0;
  Password working(file, Workspace(), CountYield);
  Check(working.Matches(kGood) && g_yields > 0, kName, "a check of the Imager's yescrypt line hands the processor back while it works");
  file.Put(kOldImagerLine);
  g_yields = 0;
  Check(small.Matches(kGood), kName, "the Imager's sha256crypt line needs no room");
  Check(working.Matches(kGood) && g_yields > 0, kName, "and its check hands the processor back as well");
  Check(prvsly::admin::PasswordWorkspaceBytes() == prvsly::crypto::kYescryptWorkspaceBytes &&
            prvsly::admin::PasswordWorkspaceBytes() > prvsly::crypto::ScryptWorkspaceBytes({}),
        kName, "the working memory a password needs is yescrypt's, which is more than scrypt's");
}

}  // namespace

int main() {
  TestUnclaimed();
  TestSetAndMatch();
  TestSalt();
  TestNotAPassword();
  TestLocked();
  TestFileGone();
  TestReplaceFails();
  TestPythonLines();
  TestWorkspace();
  TestCost();
  TestImagerLines();
  TestImagerLineWorkspace();
  return prvsly::test::Finish();
}
