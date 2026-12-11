//
// wifi_file_test.cpp
//
// Tests the Wi-Fi file on the card as the Control Board reads and writes it
// (interface/f12/wifi_file.hpp), in a folder the test makes and removes
// again: no file read as none, a file written and read back, a file longer
// than the menu's buffer read as far as it reaches, and a file in a folder
// that isn't there neither read nor written.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/f12/wifi_file.hpp"

#include "core/network/wifi_config.hpp"
#include "core/testing/check.hpp"

#include <unistd.h>

#include <array>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace {

using prvsly::test::Check;

constexpr const char *kName = "f12 wifi file";

void TestFile(const std::filesystem::path &folder) {
  const std::string path = (folder / "wpa_supplicant.conf").string();
  std::array<char, prvsly::kWifiConfigBytesMax> text{};
  Check(prvsly::f12::ReadWifiFile(path.c_str(), text).empty(), kName, "no file reads as nothing");
  Check(prvsly::f12::WriteWifiFile(path.c_str(), {.name = "Home", .password = "secret password", .country = "AT"}), kName,
        "a file is written");
  const prvsly::WifiConfig back = prvsly::ParseWifiConfig(prvsly::f12::ReadWifiFile(path.c_str(), text));
  Check(back.name == "Home" && back.password == "secret password" && back.country == "AT", kName, "and reads back as written");
  Check(prvsly::f12::WriteWifiFile(path.c_str(), {.name = "Open", .country = "CH"}) &&
            prvsly::ParseWifiConfig(prvsly::f12::ReadWifiFile(path.c_str(), text)).password.empty(),
        kName, "a second write replaces the first whole");
  std::ofstream{path} << std::string(prvsly::kWifiConfigBytesMax * 2, '#');
  Check(prvsly::f12::ReadWifiFile(path.c_str(), text).size() == text.size(), kName,
        "a file longer than the buffer is read as far as the buffer reaches");
  const std::string too_long(prvsly::kWifiConfigBytesMax, 'n');
  Check(!prvsly::f12::WriteWifiFile(path.c_str(), {.name = too_long, .country = "AT"}) &&
            prvsly::f12::ReadWifiFile(path.c_str(), text).size() == text.size(),
        kName, "a text that doesn't fit the buffer is not written, and the file stays as it was");
  const std::string elsewhere = (folder / "gone" / "wpa_supplicant.conf").string();
  Check(!prvsly::f12::WriteWifiFile(elsewhere.c_str(), {.name = "Home", .country = "AT"}) &&
            prvsly::f12::ReadWifiFile(elsewhere.c_str(), text).empty(),
        kName, "a file in a folder that isn't there is neither written nor read");
}

}  // namespace

int main() {
  std::string pattern = (std::filesystem::temp_directory_path() / "prvsly-wifi-file-XXXXXX").string();
  if (mkdtemp(pattern.data()) == nullptr) {
    Check(false, kName, "the test's folder is made");
    return prvsly::test::Finish();
  }
  TestFile(pattern);
  std::error_code ignored;
  std::filesystem::remove_all(pattern, ignored);
  return prvsly::test::Finish();
}
