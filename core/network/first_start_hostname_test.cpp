//
// first_start_hostname_test.cpp
//
// Tests the hostname a card's first start takes
// (core/network/first_start_hostname.hpp): the name as Imager 2 writes it
// into user-data, in double quotes and plain, among the file's other keys
// and with Windows line ends, a file without the line, a line under another
// key, a name that is too long, too short or holds a character no hostname
// has, a value YAML does not write, and settings that name a hostname
// already.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/network/first_start_hostname.hpp"

#include "core/settings/settings.h"
#include "core/testing/check.hpp"

#include <string>
#include <string_view>

namespace {

using prvsly::ChooseFirstStartHostname;
using prvsly::FirstStartHostname;
using prvsly::FirstStartHostnameChoice;
using prvsly::test::Check;

constexpr const char *kName = "first start hostname";

/// `user-data` as Imager 2 writes it from v2.0.12 on with a hostname, a time
/// zone, a German keyboard and a user (`generateCloudInitUserData()`).
constexpr std::string_view kImagerUserData = "#cloud-config\n"
                                             "hostname: \"next5\"\n"
                                             "manage_etc_hosts: true\n"
                                             "packages:\n"
                                             "- avahi-daemon\n"
                                             "apt:\n"
                                             "  preserve_sources_list: true\n"
                                             "timezone: \"Europe/Berlin\"\n"
                                             "keyboard:\n"
                                             "  model: pc105\n"
                                             "  layout: \"de\"\n"
                                             "user:\n"
                                             "  name: \"pi\"\n";

/// What `Taken()` gives for a file without a hostname line.
constexpr std::string_view kNone = "<none>";
/// What it gives for a line whose value is no hostname.
constexpr std::string_view kInvalid = "<invalid>";
/// What it gives where the settings' own hostname stays.
constexpr std::string_view kKeep = "<keep>";

/**
 * @brief What the first start takes from a file.
 * @param user_data The file.
 * @param has_hostname Whether the settings name a hostname already; `false`
 *        by default.
 * @return The name taken, or `kNone`, `kInvalid` or `kKeep`.
 */
std::string Taken(std::string_view user_data, bool has_hostname = false) {
  const FirstStartHostname chosen = ChooseFirstStartHostname(user_data, has_hostname);
  switch (chosen.choice) {
    case FirstStartHostnameChoice::kKeep:
      return std::string{kKeep};
    case FirstStartHostnameChoice::kNone:
      return std::string{kNone};
    case FirstStartHostnameChoice::kInvalid:
      return std::string{kInvalid};
    case FirstStartHostnameChoice::kTake:
      break;
  }
  return std::string{chosen.Name()};
}

/**
 * @brief A file whose hostname line holds a value.
 * @param value The value as the file writes it, with its quotes.
 * @return The file.
 */
std::string FileWith(std::string_view value) { return "hostname: " + std::string{value} + "\n"; }

void TestTaken() {
  Check(Taken(kImagerUserData) == "next5", kName, "Imager 2's file from v2.0.12 on gives the name in double quotes among its other keys");
  Check(Taken("#cloud-config\nhostname: next5\nmanage_etc_hosts: true\n") == "next5", kName, "Imager 2's file up to v2.0.11.1 gives the name plain");
  Check(Taken("hostname: \"studio\"\r\nmanage_etc_hosts: true\r\n") == "studio", kName, "Windows line ends");
  Check(Taken(FileWith("\"\\x6eext-5\"")) == "next-5", kName, "a value with YAML's escapes");
  Check(Taken("timezone: \"Europe/Berlin\"\nhostname: \"cube\"\n") == "cube", kName, "the line counts wherever it stands");
  Check(Taken(FileWith("\"" + std::string(PRVSLY_HOSTNAME_LENGTH_MAX, 'a') + "\"")) == std::string(PRVSLY_HOSTNAME_LENGTH_MAX, 'a'), kName,
        "a name of PRVSLY_HOSTNAME_LENGTH_MAX characters");
  Check(Taken(FileWith("ab")) == "ab", kName, "a name of PRVSLY_HOSTNAME_LENGTH_MIN characters");
}

void TestNone() {
  Check(Taken("") == kNone, kName, "no file");
  Check(Taken("#cloud-config\ntimezone: \"Europe/Berlin\"\nkeyboard:\n  layout: \"de\"\n") == kNone, kName, "a file without the line");
  Check(Taken("network:\n  hostname: \"deep\"\n") == kNone, kName, "a hostname under another key is not the card's");
  Check(Taken("hostname:next5\n") == kNone, kName, "a key ends in a blank, so this line is no key");
  Check(Taken("hostnames: \"next5\"\npreserve_hostname: true\n") == kNone, kName, "another key that holds the word");
}

void TestInvalid() {
  Check(Taken(FileWith("\"" + std::string(PRVSLY_HOSTNAME_LENGTH_MAX + 1, 'a') + "\"")) == kInvalid, kName,
        "a name longer than PRVSLY_HOSTNAME_LENGTH_MAX");
  Check(Taken(FileWith("\"a\"")) == kInvalid, kName, "a name shorter than PRVSLY_HOSTNAME_LENGTH_MIN");
  Check(Taken("hostname:\n") == kInvalid && Taken(FileWith("\"\"")) == kInvalid, kName, "an empty name");
  Check(Taken(FileWith("\"next 5\"")) == kInvalid, kName, "a space");
  Check(Taken(FileWith("\"next_5\"")) == kInvalid, kName, "an underscore");
  Check(Taken(FileWith("\"next5.fritz.box\"")) == kInvalid, kName, "a name with a domain");
  Check(Taken(FileWith("\"n\\xe4xt5\"")) == kInvalid, kName, "a character outside ASCII");
  Check(Taken(FileWith("\"-next5\"")) == kInvalid && Taken(FileWith("\"next5-\"")) == kInvalid, kName, "a hyphen at either end");
  Check(Taken(FileWith("\"next\\05\"")) == kInvalid, kName, "a 0 byte in the name");
  Check(Taken(FileWith("\"ne\\qxt5\"")) == kInvalid, kName, "an escape YAML does not have");
  Check(Taken(FileWith("\"next5")) == kInvalid, kName, "a quote that is not closed");
  Check(Taken("hostname: \"-bad\"\nhostname: \"good\"\n") == kInvalid, kName, "the first line counts, also where a later one holds a hostname");
  const FirstStartHostname invalid = ChooseFirstStartHostname(FileWith("\"next 5\""), false);
  Check(invalid.Name().empty(), kName, "a value that is no hostname leaves no name");
}

void TestKept() {
  Check(Taken(kImagerUserData, true) == kKeep, kName, "settings that name a hostname keep it, whatever the file holds");
  Check(Taken("", true) == kKeep, kName, "and without a file");
  Check(ChooseFirstStartHostname(kImagerUserData, true).Name().empty(), kName, "and take no name");
}

}  // namespace

int main() {
  TestTaken();
  TestNone();
  TestInvalid();
  TestKept();
  return prvsly::test::Finish();
}
