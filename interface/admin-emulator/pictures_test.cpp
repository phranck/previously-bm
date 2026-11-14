/**
 * @file pictures_test.cpp
 * @brief Tests the kept pictures' names (`pictures.hpp`): what a picture is kept as, which names a request may ask for, what a browser is told each is, and the place in memory that holds them.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/allocation_failure.hpp"
#include "core/testing/check.hpp"
#include "interface/admin-emulator/memory_pictures.hpp"
#include "interface/admin-emulator/pictures.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace {

using prvsly::CardTime;
using prvsly::admin::KeptName;
using prvsly::admin::MemoryPictures;
using prvsly::admin::PictureContentType;
using prvsly::admin::PictureNameOf;
using prvsly::test::Check;

constexpr const char *kName = "pictures";
constexpr CardTime kMorning{.year = 2026, .month = 9, .day = 16, .hour = 8, .minute = 5, .second = 9};
constexpr std::array<std::uint8_t, 4> kBytes{0x89, 'P', 'N', 'G'};

/** @brief A kept name as text. @param name The name. @return It. */
std::string Text(const std::array<char, prvsly::admin::kKeptNameBytes> &name) { return {name.begin(), name.end()}; }

void TestAKeptPictureIsNamedForItsMoment() {
  Check(Text(KeptName(kMorning)) == "Screen 2026-09-16 08.05.09.png", kName, "a picture is named for the moment it was taken, two digits a field");
  Check(Text(KeptName({})) == "Screen 0000-00-00 00.00.00.png", kName, "a moment nobody knows is all zeros");
  Check(Text(KeptName({.year = 12026, .month = 12, .day = 31, .hour = 23, .minute = 59, .second = 59})) == "Screen 2026-12-31 23.59.59.png", kName,
        "a year past 9999 keeps its last four digits");
  Check(PictureNameOf(Text(KeptName(kMorning))).has_value(), kName, "and the name is one a request may ask for");
}

void TestANameIsReadAsAName() {
  Check(PictureNameOf("Screen 2026-09-16 08.00.00.png") == "Screen 2026-09-16 08.00.00.png", kName, "a picture's name is its name");
  Check(PictureNameOf("../../../etc/passwd.png") == "passwd.png" && PictureNameOf("/etc/a.gif") == "a.gif", kName, "everything up to the last slash is thrown away");
  Check(!PictureNameOf("../../../etc/passwd") && !PictureNameOf("/etc/passwd") && !PictureNameOf("previously.password"), kName, "and what is left must be a picture");
  Check(!PictureNameOf("") && !PictureNameOf("a/") && !PictureNameOf(".") && !PictureNameOf("..") && !PictureNameOf("../.."), kName, "no empty name and no folder's");
  Check(!PictureNameOf("..\\previously.png") && !PictureNameOf("SD:x.png") && !PictureNameOf(std::string_view("a\x01.png", 6)) && !PictureNameOf("a\x7F.png"), kName,
        "no backslash, colon or control character, which FatFs reads as more than a name");
  Check(!PictureNameOf(".png") && !PictureNameOf("notes.txt") && !PictureNameOf("a.png.txt"), kName, "nothing that only looks like a picture");
  Check(PictureNameOf("A.PNG") && PictureNameOf("b.Jpeg") && PictureNameOf("c.tif") && PictureNameOf("d.TIFF") && PictureNameOf("e.gif") && PictureNameOf("f.jpg"), kName,
        "every picture Preview opens, its suffix in any case");
  Check(PictureNameOf(std::string(prvsly::admin::kPictureNameBytesMax - 4, 'a') + ".png") && !PictureNameOf(std::string(prvsly::admin::kPictureNameBytesMax - 3, 'a') + ".png"), kName,
        "a name of the longest FAT takes, and none longer");
}

void TestABrowserIsToldWhatAPictureIs() {
  Check(PictureContentType("a.png") == "image/png" && PictureContentType("a.TIF") == "image/tiff" && PictureContentType("a.jpeg") == "image/jpeg" && PictureContentType("a.gif") == "image/gif",
        kName, "each picture's type is its suffix's");
  Check(PictureContentType("unknown") == "image/png", kName, "and a name of no picture is taken as a PNG");
}

void TestTheMemoryKeepsPictures() {
  MemoryPictures pictures;
  pictures.SetTime(kMorning);
  const auto kept = pictures.Keep(kBytes);
  Check(kept && Text(*kept) == "Screen 2026-09-16 08.05.09.png" && pictures.Files().size() == 1, kName, "a picture is kept under its name");
  const prvsly::admin::OpenedBody opened = pictures.Open(Text(*kept));
  const prvsly::admin::BodySource *body = opened.body;
  std::array<char, 8> read{};
  Check(opened.outcome == prvsly::admin::BodyOpen::kOpened && body != nullptr && body->Size() == kBytes.size() && body->Read(0, read) == kBytes.size() && read.at(1) == 'P', kName,
        "and opens as a body of its bytes");
  body->Release();
  Check(pictures.Open("other.png").outcome == prvsly::admin::BodyOpen::kAbsent && !pictures.Remove("other.png"), kName, "a name nothing is kept under opens nothing and removes nothing");
  Check(pictures.Remove(Text(*kept)) && pictures.Files().empty(), kName, "a kept picture is removed");
  pictures.SetFull(true);
  Check(!pictures.Keep(kBytes) && pictures.Files().empty(), kName, "a full place keeps nothing");
}

void TestAPictureWithoutMemoryCannotOpen() {
  MemoryPictures pictures;
  pictures.SetTime(kMorning);
  const auto kept = pictures.Keep(kBytes);
  Check(kept.has_value(), kName, "the picture exists before its body buffer fails");
  const std::string name = Text(*kept);
  prvsly::test::SetAllocationFailure(true);
  const prvsly::admin::OpenedBody refused = pictures.Open(name);
  Check(refused.outcome == prvsly::admin::BodyOpen::kBusy && refused.body == nullptr, kName, "a picture whose body cannot be allocated is unavailable");
  prvsly::test::SetAllocationFailure(false);
}

}  // namespace

int main() {
  TestAKeptPictureIsNamedForItsMoment();
  TestANameIsReadAsAName();
  TestABrowserIsToldWhatAPictureIs();
  TestTheMemoryKeepsPictures();
  TestAPictureWithoutMemoryCannotOpen();
  return prvsly::test::Finish();
}
