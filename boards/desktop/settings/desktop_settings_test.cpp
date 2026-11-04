//
// desktop_settings_test.cpp
//
// Tests the desktop simulator's settings (boards/desktop/settings/
// desktop_settings.hpp) in a folder of the test's own: the settings file
// wins over the command line, a missing file holds none, a setting changed
// is saved and read again on the next start, and nothing is saved without
// a file named.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "boards/desktop/settings/desktop_settings.hpp"
#include "core/testing/check.hpp"

#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace {

using prvsly::desktop::DesktopSettings;
using prvsly::test::Check;

constexpr const char *kName = "desktop settings";

void TestLoadAndSave() {
  const std::filesystem::path folder =
      std::filesystem::temp_directory_path() / ("prvsly-settings-" + std::to_string(getpid()));
  std::filesystem::create_directories(folder);
  const std::filesystem::path path = folder / "previously.cfg";
  std::ofstream{path} << "hostname=cube\n";

  DesktopSettings settings;
  (void)settings.Load("hostname=next root=.", path.string());
  Check(std::string_view{settings.Text("hostname", "")} == "cube" && std::string_view{settings.Text("root", "")} == ".",
        kName, "the file wins over the command line");
  Check(settings.Set("volume", "40") && settings.Save(), kName, "a setting changed is saved");
  Check(!std::filesystem::exists(folder / "previously.cfg.new"), kName, "and the new file takes the old one's place");

  DesktopSettings next_start;
  (void)next_start.Load("", path.string());
  Check(next_start.Integer("volume", 0) == 40 && std::string_view{next_start.Text("hostname", "")} == "cube", kName,
        "and read again on the next start, with what the file had");

  // A new file that can't be written: the old one stays as it was.
  std::filesystem::create_directory(folder / "previously.cfg.new");
  Check(next_start.Set("volume", "10") && !next_start.Save(), kName, "a new file that can't be written is no save");
  DesktopSettings after_failure;
  (void)after_failure.Load("", path.string());
  Check(after_failure.Integer("volume", 0) == 40, kName, "and the old file stays as it was");

  DesktopSettings no_file;
  (void)no_file.Load("volume=7", (folder / "missing.cfg").string());
  Check(no_file.Integer("volume", 0) == 7, kName, "a missing file holds no settings");
  std::filesystem::remove_all(folder);

  DesktopSettings unnamed;
  Check(!unnamed.Save(), kName, "nothing is saved without a file named");
}

}  // namespace

int main() {
  TestLoadAndSave();
  return prvsly::test::Finish();
}
