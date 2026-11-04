//
// sim_picture_test.cpp
//
// Tests the desktop simulator's picture (boards/desktop/picture/
// sim_picture.hpp): the frame buffer starts black, a screenshot holds the
// part shown, byte for byte as core/screenshot makes it, and is refused for
// nothing shown or a part outside the frame buffer, the live page gets the
// part's rows, and a picture in place of the emulator's is what both show,
// whole, until the emulator's is shown again.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "boards/desktop/picture/sim_picture.hpp"
#include "core/screenshot/screenshot.h"
#include "core/testing/check.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <unistd.h>
#include <vector>

namespace {

using prvsly::desktop::PictureView;
using prvsly::desktop::SimPicture;
using prvsly::test::Check;

constexpr const char *kName = "desktop picture";
constexpr int kWidth = 6;
constexpr int kHeight = 4;
/// A step between the test pattern's pixels, so each has its own color.
constexpr std::uint16_t kPatternStep = 0x0841;
/// The picture in place of the emulator's in the tests: three by two, each
/// pixel its own number.
constexpr std::array<std::uint16_t, 6> kReplacement{1, 2, 3, 4, 5, 6};
constexpr int kReplacementWidth = 3;
constexpr int kReplacementHeight = 2;

/**
 * @brief A file's bytes.
 * @param path Its path.
 * @return Them, or none if it can't be read.
 */
std::vector<unsigned char> ReadFile(const std::filesystem::path &path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

/**
 * @brief A picture of the test's size, open, each pixel a color of its own.
 * @param picture The picture.
 */
void OpenPattern(SimPicture &picture) {
  (void)picture.Open(kWidth, kHeight);
  for (std::size_t index = 0; index < picture.Pixels().size(); ++index) {
    picture.Pixels()[index] = static_cast<std::uint16_t>(index * kPatternStep);
  }
}

/**
 * @brief Saves a screenshot and compares it with what core/screenshot makes
 *        of the picture's screen.
 * @param picture The picture.
 * @param file The file's name in the temporary folder, made unique by the
 *        process.
 * @return Whether it was saved and holds those bytes.
 */
bool SavesAsCore(const SimPicture &picture, const std::string &file) {
  const std::filesystem::path path = std::filesystem::temp_directory_path() / (file + std::to_string(getpid()) + ".ppm");
  const bool saved = picture.SaveScreenshot(path.c_str());
  const prvsly_screen screen = picture.Screen();
  std::vector<unsigned char> expected(prvsly_screenshot_ppm_size(screen.width, screen.height));
  expected.resize(prvsly_screenshot_ppm(&screen, expected.data(), static_cast<unsigned>(expected.size())));
  const bool same = saved && ReadFile(path) == expected;
  std::filesystem::remove(path);
  return same;
}

void TestScreenshot() {
  SimPicture picture;
  Check(picture.Open(kWidth, kHeight) && picture.Pitch() == kWidth, kName, "a frame buffer of the size asked");
  Check(std::ranges::all_of(picture.Pixels(), [](std::uint16_t pixel) { return pixel == 0; }), kName, "black at first");
  OpenPattern(picture);
  const PictureView view{.left = 1, .top = 1, .width = 3, .height = 2};
  picture.SetView(view);
  Check(picture.View().left == view.left && picture.View().width == view.width, kName, "the part shown is as set");
  Check(SavesAsCore(picture, "prvsly-picture-"), kName, "the part shown is saved as core/screenshot makes it");
}

void TestRefused() {
  SimPicture picture;
  const std::filesystem::path path =
      std::filesystem::temp_directory_path() / ("prvsly-refused-" + std::to_string(getpid()) + ".ppm");
  Check(!picture.SaveScreenshot(path.c_str()), kName, "no screenshot before anything is shown");
  (void)picture.Open(kWidth, kHeight);
  picture.SetView({.left = 0, .top = 2, .width = kWidth, .height = kHeight});
  Check(!picture.SaveScreenshot(path.c_str()) && !std::filesystem::exists(path), kName,
        "nor of a part below the frame buffer");
  picture.SetView({.left = 2, .top = 0, .width = kWidth, .height = kHeight});
  Check(!picture.SaveScreenshot(path.c_str()) && !std::filesystem::exists(path), kName, "nor of one past its right side");
  Check(!picture.Open(0, kHeight), kName, "and no frame buffer without a size");
}

void TestShown() {
  SimPicture picture;
  Check(picture.Shown() == nullptr, kName, "the live page gets nothing before anything is shown");
  OpenPattern(picture);
  picture.SetView({.left = 1, .top = 2, .width = kWidth - 1, .height = kHeight - 2});
  Check(picture.Shown() == &picture.Pixels()[(2 * kWidth) + 1] && picture.Screen().pitch == kWidth, kName,
        "and the part's first pixel for a part inside, its rows the frame buffer's width apart");
  // Its first pixel is inside, its last row and column are not.
  picture.SetView({.left = 1, .top = 2, .width = kWidth, .height = kHeight - 2});
  Check(picture.Shown() == nullptr, kName, "and nothing for a part running past the right side");
  picture.SetView({.left = 1, .top = 2, .width = kWidth - 1, .height = kHeight});
  Check(picture.Shown() == nullptr, kName, "or past the bottom");
}

void TestReplacement() {
  SimPicture picture;
  OpenPattern(picture);
  const PictureView view{.left = 1, .top = 1, .width = 3, .height = 2};
  picture.SetView(view);
  picture.SetReplacement({.pixels = kReplacement.data(), .width = kReplacementWidth, .height = kReplacementHeight, .border = 0});
  const prvsly_screen screen = picture.Screen();
  Check(picture.Shown() == kReplacement.data() && screen.width == kReplacementWidth && screen.height == kReplacementHeight &&
            screen.pitch == kReplacementWidth,
        kName, "the live page shows a picture in place of the emulator's, whole");
  Check(SavesAsCore(picture, "prvsly-replacement-"), kName, "and so does a screenshot, as core/screenshot makes it");
  picture.SetReplacement({});
  Check(picture.Shown() == &picture.Pixels()[kWidth + 1] && picture.View().width == view.width, kName,
        "until the emulator's is shown again, with its part as it was");
}

}  // namespace

int main() {
  TestScreenshot();
  TestRefused();
  TestShown();
  TestReplacement();
  return prvsly::test::Finish();
}
