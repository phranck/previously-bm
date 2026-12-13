/**
 * @file first_start_files_test.cpp
 * @brief Tests the files of a card's first start (`first_start_files.hpp`):
 *        each one's path and name, and which names name one.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/settings/first_start_files.hpp"
#include "core/settings/settings.h"
#include "core/testing/check.hpp"

#include <array>
#include <string>
#include <string_view>

namespace {

using prvsly::FindFirstStartFile;
using prvsly::FirstStartFile;
using prvsly::FirstStartFileName;
using prvsly::FirstStartFilePath;
using prvsly::test::Check;

/// The name the checks of this file carry.
constexpr const char *kName = "first start files";

void TestPathsAndNames() {
  Check(FirstStartFilePath(FirstStartFile::kUserData) == "/user-data" && FirstStartFileName(FirstStartFile::kUserData) == "user-data", kName,
        "the Imager's user-data lies in the card's root");
  Check(FirstStartFilePath(FirstStartFile::kNetworkConfig) == "/network-config" && FirstStartFileName(FirstStartFile::kNetworkConfig) == "network-config", kName,
        "so does its network-config");
  Check(FirstStartFilePath(FirstStartFile::kCommandLine) == "/cmdline.txt" && FirstStartFileName(FirstStartFile::kCommandLine) == "cmdline.txt", kName, "and the command line");
  Check(FirstStartFilePath(FirstStartFile::kSettings) == std::string("/") + PRVSLY_SETTINGS_FILE && FirstStartFileName(FirstStartFile::kSettings) == PRVSLY_SETTINGS_FILE, kName,
        "the settings file has the name the settings give it");
  for (const prvsly::FirstStartFilePlace &place : prvsly::kFirstStartFiles) {
    Check(FirstStartFilePath(place.file) == place.path && place.path.starts_with(prvsly::kCardRoot) && !FirstStartFileName(place.file).empty(), kName,
          "every file has a path from the card's root and a name");
  }
}

void TestNamesFound() {
  for (const prvsly::FirstStartFilePlace &place : prvsly::kFirstStartFiles) {
    Check(FindFirstStartFile(FirstStartFileName(place.file)) == place.file, kName, "a file's own name names it");
  }
  const std::array<std::string_view, 9> others{"", "/user-data", "User-Data", "user-data ", "user-data.old", "config.txt", "previously.password", "../user-data", "disks/user-data"};
  for (const std::string_view name : others) {
    Check(!FindFirstStartFile(name).has_value(), kName, "an empty name, a path, another case, a longer name and any other file's name name none");
  }
}

}  // namespace

int main() {
  TestPathsAndNames();
  TestNamesFound();
  return prvsly::test::Finish();
}
