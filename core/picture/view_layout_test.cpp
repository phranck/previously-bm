//
// view_layout_test.cpp
//
// Tests of core/picture/view_layout.*: where the emulator's view goes on the
// screen, in whole multiples and filling it, scaled, on the framebuffer's
// alignment and the HVS's, and a picture in place of it bordered to fill the
// screen; against values worked out by hand.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/picture/view_layout.hpp"
#include "core/testing/check.hpp"

#include <limits>

namespace {

using prvsly::test::Check;

constexpr const char *kName = "view layout";
constexpr double kNextAspect = 1120.0 / 832.0;

bool Is(const av::Placement &placement, const av::Placement &expected) {
  return placement.left == expected.left && placement.top == expected.top && placement.width == expected.width &&
         placement.height == expected.height && placement.whole_multiple == expected.whole_multiple;
}

// The NeXT's 832 lines, sharp, filling SCREEN as on the HVS.
av::Placement NextFilling(const kms::Size &screen) {
  return av::PlaceView(
      screen, {.view_height = 832, .aspect = kNextAspect, .scale = 1.0, .fit = av::PictureFit::Fill},
      av::kHvsAlignment);
}

void TestSharp() {
  // The NeXT's 1120x832 on 1080p, 16-bit framebuffer: one display line an
  // emulated line, centred.
  const av::Placement next = av::PlaceView({.width = 1920, .height = 1080},
                                           {.view_height = 832, .aspect = kNextAspect, .scale = 1.0},
                                           av::FramebufferAlignment(16));
  Check(Is(next, {.left = 400, .top = 124, .width = 1120, .height = 832, .whole_multiple = true}), kName,
        "1120x832 sharp on 1920x1080: centred, each line once");

  // 240 lines on 1080p: four display lines each.
  const av::Placement small = av::PlaceView({.width = 1920, .height = 1080},
                                            {.view_height = 240, .aspect = 4.0 / 3.0, .scale = 1.0},
                                            av::kHvsAlignment);
  Check(Is(small, {.left = 320, .top = 60, .width = 1280, .height = 960, .whole_multiple = true}), kName,
        "240 lines on 1080: four times, 1280x960 centred");

  // More lines than the screen: shrunk to the screen's height.
  const av::Placement tall = av::PlaceView({.width = 1280, .height = 720},
                                           {.view_height = 832, .aspect = kNextAspect, .scale = 1.0},
                                           av::kHvsAlignment);
  Check(Is(tall, {.left = 155, .top = 0, .width = 969, .height = 720, .whole_multiple = false}), kName,
        "832 lines on 720: shrunk to the screen's height");

  // A 4:3 screen narrower than the picture: shrunk to its width, 1024 x
  // 832 / 1120 = 760.7 lines.
  const av::Placement narrow = av::PlaceView({.width = 1024, .height = 768},
                                             {.view_height = 832, .aspect = kNextAspect, .scale = 1.0},
                                             av::kHvsAlignment);
  Check(Is(narrow, {.left = 0, .top = 4, .width = 1023, .height = 760, .whole_multiple = false}), kName,
        "832 lines on 1024x768: shrunk to the screen's width");
}

void TestSharpFilling() {
  // next5's panel, 2048x1536: the width filled, 2048 x 832 / 1120 = 1521.4
  // lines, square pixels.
  Check(Is(NextFilling({.width = 2048, .height = 1536}),
           {.left = 0, .top = 7, .width = 2048, .height = 1521, .whole_multiple = false}),
        kName, "1120x832 filling 2048x1536: the width filled");
  // next4's panel, 1024x600: the height filled, shrunk, 600 x 1120 / 832 =
  // 807.7 pixels.
  Check(Is(NextFilling({.width = 1024, .height = 600}),
           {.left = 108, .top = 0, .width = 808, .height = 600, .whole_multiple = false}),
        kName, "1120x832 filling 1024x600: the height filled, shrunk");
  Check(Is(NextFilling({.width = 1920, .height = 1080}),
           {.left = 233, .top = 0, .width = 1454, .height = 1080, .whole_multiple = false}),
        kName, "1120x832 filling 1920x1080");

  const av::Placement third = av::PlaceView(
      {.width = 1920, .height = 1080},
      {.view_height = 360, .aspect = 4.0 / 3.0, .scale = 1.0, .fit = av::PictureFit::Fill},
      av::kHvsAlignment);
  Check(Is(third, {.left = 240, .top = 0, .width = 1440, .height = 1080, .whole_multiple = true}), kName,
        "360 lines filling 1080: three times, a whole multiple");
  const av::Placement fraction = av::PlaceView(
      {.width = 1920, .height = 1080},
      {.view_height = 240, .aspect = 4.0 / 3.0, .scale = 1.0, .fit = av::PictureFit::Fill},
      av::kHvsAlignment);
  Check(Is(fraction, {.left = 240, .top = 0, .width = 1440, .height = 1080, .whole_multiple = false}), kName,
        "240 lines filling 1080: 4.5 times, not a whole multiple");
}

void TestScaleAndAlignment() {
  // Filling at 90 %, 32-bit framebuffer: the width a multiple of 4
  // pixels, the left edge of 2.
  const av::Placement scaled = av::PlaceView({.width = 1920, .height = 1080},
                                               {.view_height = 832, .aspect = kNextAspect, .scale = 0.9, .fit = av::PictureFit::Fill},
                                               av::FramebufferAlignment(32));
  Check(Is(scaled, {.left = 306, .top = 54, .width = 1308, .height = 972, .whole_multiple = false}), kName,
        "filling at 90 %: 1308x972, aligned for 32-bit");

  // A scale out of range counts as 1.
  const av::Placement whole = av::PlaceView({.width = 1280, .height = 720},
                                            {.view_height = 400, .aspect = 4.0 / 3.0, .scale = 0.05, .fit = av::PictureFit::Fill},
                                            av::kHvsAlignment);
  Check(Is(whole, {.left = 160, .top = 0, .width = 960, .height = 720, .whole_multiple = false}), kName,
        "a scale of 0.05 fills the height");

  // 8-bit framebuffer: widths a multiple of 16 pixels, left edges of 8.
  const av::Placement indexed = av::PlaceView({.width = 1366, .height = 768},
                                              {.view_height = 600, .aspect = 1.3, .scale = 1.0, .fit = av::PictureFit::Fill},
                                              av::FramebufferAlignment(8));
  Check(Is(indexed, {.left = 184, .top = 0, .width = 992, .height = 768, .whole_multiple = false}), kName,
        "8-bit: 998 pixels wide becomes 992, the left edge 187 becomes 184");

  // An aspect that isn't a number is square.
  const av::Placement square = av::PlaceView(
      {.width = 1280, .height = 720},
      {.view_height = 400, .aspect = std::numeric_limits<double>::quiet_NaN(), .scale = 1.0, .fit = av::PictureFit::Fill},
      av::kHvsAlignment);
  Check(Is(square, {.left = 280, .top = 0, .width = 720, .height = 720, .whole_multiple = false}), kName,
        "no aspect: square");
}

/**
 * @brief Whether a picture bordered for a screen is as worked out by hand,
 *        and fills the screen when it is placed at whole multiples as the Pi
 *        places it.
 * @param screen The screen.
 * @param expected The bordered picture worked out by hand.
 * @return `true` if both hold.
 */
bool BordersTo(const kms::Size &screen, const av::Bordered &expected) {
  constexpr kms::Size kPicture = {.width = 800, .height = 600};
  const av::Bordered bordered = av::BorderPicture(screen, kPicture);
  const av::Placement placed = av::PlaceView(
      screen,
      {.view_height = bordered.size.height,
       .aspect = static_cast<double>(bordered.size.width) / bordered.size.height},
      av::kHvsAlignment);
  return bordered.size.width == expected.size.width && bordered.size.height == expected.size.height &&
         bordered.left == expected.left && bordered.top == expected.top && placed.width == screen.width &&
         placed.height == screen.height;
}

void TestBorder() {
  Check(BordersTo({.width = 2048, .height = 1536}, {.size = {.width = 1024, .height = 768}, .left = 112, .top = 84}), kName,
        "800x600 on next5's 2048x1536: shown twice, bordered to 1024x768, filling the screen");
  Check(BordersTo({.width = 1024, .height = 600}, {.size = {.width = 1024, .height = 600}, .left = 112, .top = 0}), kName,
        "on next4's 1024x600: bordered at the sides");
  Check(BordersTo({.width = 3840, .height = 2160}, {.size = {.width = 1280, .height = 720}, .left = 240, .top = 60}), kName,
        "on 3840x2160: three times, 1280x720");
  const av::Bordered odd = av::BorderPicture({.width = 2051, .height = 1537}, {.width = 800, .height = 600});
  Check(odd.size.width == 1025 && odd.size.height == 768 && odd.left == 112 && odd.top == 84, kName,
        "a side not a multiple of two loses a column or a line");
  const av::Bordered small = av::BorderPicture({.width = 640, .height = 480}, {.width = 800, .height = 600});
  const av::Bordered none = av::BorderPicture({.width = 640, .height = 480}, {.width = 0, .height = 600});
  Check(small.size.width == 800 && small.size.height == 600 && small.left == 0 && small.top == 0 &&
            none.size.width == 0 && none.size.height == 600,
        kName, "a smaller screen gives the picture alone, and a picture of no width nothing");
}

}  // namespace

int main() {
  TestSharp();
  TestSharpFilling();
  TestScaleAndAlignment();
  TestBorder();
  return prvsly::test::Finish();
}
