//
// first_start_password_test.cpp
//
// Tests the admin password a card's first start takes
// (core/settings/first_start_password.hpp): the line as each version of
// Raspberry Pi Imager writes it into user-data, below `user:` and as an entry
// of `users:`, in double quotes and plain, with Windows line ends, a file
// without the line, a line below another key, a value that is too long or
// that YAML does not write, and a card that has a password file already.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/settings/first_start_password.hpp"

#include "core/testing/check.hpp"

#include <string>
#include <string_view>

namespace {

using prvsly::ChooseFirstStartPassword;
using prvsly::FirstStartPassword;
using prvsly::FirstStartPasswordChoice;
using prvsly::kFirstStartPasswordBytesMax;
using prvsly::test::Check;

constexpr const char *kName = "first start password";

/// The yescrypt line Raspberry Pi Imager's code makes for "a good password".
constexpr std::string_view kLine = "$y$jB5$93rAjU5JiY1HhRZSk2aEY/$1pFZhX1GqWYGsEELfV.EfjqBfYKOopxeDF0K9DWrwoB";
/// The sha256crypt line it makes for the same password for a system from before 2023.
constexpr std::string_view kOldLine = "$5$Kq3/xT.9Lm$HlofVmUzEHHq97ojYHZNEmlbJWNhADbhJr4tR2knO4B";

/// What `Taken()` gives for a file without a password line.
constexpr std::string_view kNone = "<none>";
/// What it gives for a line whose value cannot be read.
constexpr std::string_view kUnreadable = "<unreadable>";
/// What it gives where the card's own password file stays.
constexpr std::string_view kKeep = "<keep>";

/**
 * @brief What the first start takes from a file.
 * @param user_data The file.
 * @param has_password_file Whether the card has a password file already;
 *        `false` by default.
 * @return The line taken, or `kNone`, `kUnreadable` or `kKeep`.
 */
std::string Taken(std::string_view user_data, bool has_password_file = false) {
  const FirstStartPassword chosen = ChooseFirstStartPassword(user_data, has_password_file);
  switch (chosen.choice) {
    case FirstStartPasswordChoice::kKeep:
      return std::string{kKeep};
    case FirstStartPasswordChoice::kNone:
      return std::string{kNone};
    case FirstStartPasswordChoice::kUnreadable:
      return std::string{kUnreadable};
    case FirstStartPasswordChoice::kTake:
      break;
  }
  return std::string{chosen.Line()};
}

/**
 * @brief `user-data` as Imager 2 writes it from v2.0.9 on, with a hostname, a
 *        keyboard and a user (`generateCloudInitUserData()`).
 * @param value The value of the user's password line as the file writes it,
 *        with its quotes.
 * @return The file.
 */
std::string UserFile(std::string_view value) {
  return "#cloud-config\n"
         "hostname: \"next5\"\n"
         "manage_etc_hosts: true\n"
         "keyboard:\n"
         "  model: pc105\n"
         "  layout: \"de\"\n"
         "user:\n"
         "  name: \"next\"\n"
         "  shell: /bin/bash\n"
         "  lock_passwd: false\n"
         "  passwd: " +
         std::string{value} +
         "\n"
         "  sudo: ALL=(ALL) NOPASSWD:ALL\n"
         "ssh_pwauth: true\n";
}

/**
 * @brief `user-data` as the Imager writes it up to v2.0.8, with the user as
 *        the entry of a list.
 * @param value The value of the user's password line as the file writes it.
 * @return The file.
 */
std::string UsersFile(std::string_view value) {
  return "#cloud-config\n"
         "hostname: next5\n"
         "users:\n"
         "- name: next\n"
         "  groups: users,adm,dialout,audio,netdev,video,plugdev,cdrom,games,input,gpio,spi,i2c,render,sudo\n"
         "  shell: /bin/bash\n"
         "  lock_passwd: false\n"
         "  passwd: " +
         std::string{value} +
         "\n"
         "ssh_pwauth: true\n";
}

/**
 * @brief A text in double quotes.
 * @param text Any text without a quote or a backslash.
 * @return @p text as YAML writes it in double quotes.
 */
std::string Quoted(std::string_view text) { return "\"" + std::string{text} + "\""; }

void TestTaken() {
  Check(Taken(UserFile(Quoted(kLine))) == kLine, kName, "Imager 2's file from v2.0.9 on gives the line below user: in double quotes");
  Check(Taken(UsersFile(Quoted(kLine))) == kLine, kName, "its file from v2.0.2 to v2.0.8 gives the line of the list's entry in double quotes");
  Check(Taken(UsersFile(kLine)) == kLine, kName, "the file of the versions before gives it plain");
  Check(Taken(UserFile(Quoted(kOldLine))) == kOldLine && Taken(UsersFile(kOldLine)) == kOldLine, kName, "a sha256crypt line is taken as well");
  Check(Taken("user:\r\n  name: \"next\"\r\n  passwd: " + Quoted(kLine) + "\r\n") == kLine, kName, "Windows line ends");
  Check(Taken("users:\n  - name: next\n    passwd: " + std::string{kLine} + "\n") == kLine, kName, "a list whose entries are indented");
  Check(Taken("users:\n- default\n- name: next\n  passwd: " + std::string{kLine} + "\n") == kLine, kName, "the list's second entry");
  Check(Taken("user:\n  passwd: \"\\x24y$jB5$salt$hash\"\n") == "$y$jB5$salt$hash", kName, "a value with YAML's escapes");
  Check(Taken("user:\n  # the fleet's user\n\n  passwd: " + Quoted(kLine) + "\n") == kLine, kName, "a comment and an empty line between do not end the user's lines");
  Check(Taken("user:\n  passwd: \"!\"\n") == "!" && Taken("user:\n  passwd:\n").empty(), kName,
        "a value that is no hash is taken as it is, for the admin to refuse");
  const std::string longest(kFirstStartPasswordBytesMax, 'a');
  Check(Taken(UserFile(Quoted(longest))) == longest, kName, "a value of kFirstStartPasswordBytesMax bytes");
  Check(Taken("user:\n  passwd: \"first\"\n  passwd: \"second\"\n") == "first", kName, "the first line counts");
}

void TestNone() {
  Check(Taken("") == kNone, kName, "no file");
  Check(Taken("#cloud-config\nhostname: \"next5\"\nkeyboard:\n  layout: \"de\"\n") == kNone, kName, "a file without a user");
  Check(Taken("user:\n  name: \"next\"\n  lock_passwd: true\n  ssh_authorized_keys:\n    - ssh-ed25519 AAAA\n") == kNone, kName,
        "a user without a password, as the Imager writes one that signs in with a key");
  Check(Taken("chpasswd:\n  passwd: " + Quoted(kLine) + "\n") == kNone, kName, "a password line below another key is not the user's");
  Check(Taken("user:\n  name: \"next\"\nssh_pwauth: true\nother:\n  passwd: " + Quoted(kLine) + "\n") == kNone, kName,
        "nor one below a key after the user's lines");
  Check(Taken("passwd: " + Quoted(kLine) + "\n") == kNone, kName, "nor one that is not indented");
  Check(Taken("user:\n  passwd:" + std::string{kLine} + "\n") == kNone, kName, "a key ends in a blank, so this line is no key");
  Check(Taken("user:\n  lock_passwd: false\n  passwd_file: " + Quoted(kLine) + "\n") == kNone, kName, "another key that holds the word");
  Check(Taken("users_extra:\n  passwd: " + Quoted(kLine) + "\n") == kNone, kName, "a key that only starts as users does");
  Check(Taken("- name: next\n  passwd: " + Quoted(kLine) + "\n") == kNone, kName, "an entry of a list no users: began");
}

void TestUnreadable() {
  Check(Taken(UserFile(Quoted(std::string(kFirstStartPasswordBytesMax + 1, 'a')))) == kUnreadable, kName, "a value longer than kFirstStartPasswordBytesMax");
  Check(Taken(UserFile("\"" + std::string{kLine})) == kUnreadable, kName, "a quote that is not closed");
  Check(Taken(UserFile("\"$y$\\qjB5\"")) == kUnreadable, kName, "an escape YAML does not have");
  Check(Taken("user:\n  passwd: \"not closed\n  passwd: " + Quoted(kLine) + "\n") == kUnreadable, kName,
        "the first line counts, also where a later one could be read");
  Check(ChooseFirstStartPassword(UserFile("\"" + std::string{kLine}), false).Line().empty(), kName, "a value that cannot be read leaves no line");
}

void TestKept() {
  Check(Taken(UserFile(Quoted(kLine)), true) == kKeep, kName, "a card with a password file keeps it, whatever user-data holds");
  Check(Taken("", true) == kKeep, kName, "and without a file");
  Check(ChooseFirstStartPassword(UserFile(Quoted(kLine)), true).Line().empty(), kName, "and takes no line");
}

}  // namespace

int main() {
  TestTaken();
  TestNone();
  TestUnreadable();
  TestKept();
  return prvsly::test::Finish();
}
