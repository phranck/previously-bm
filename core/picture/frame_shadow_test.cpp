//
// frame_shadow_test.cpp
//
// Tests of core/picture/frame_shadow.*: the sharp picture on the HVS is drawn
// whole into each buffer once, then only the lines that changed since that
// buffer was drawn, and a buffer showing the view as it is needs nothing.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/picture/frame_shadow.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace {

using prvsly::test::Check;

constexpr const char *kName = "frame shadow";

// A 6x4 picture with a 4x3 view at (1, 1).
constexpr unsigned kPitch = 6;
constexpr unsigned kLines = 4;

struct Fixture {
  std::array<std::uint16_t, kPitch * kLines> pixels{};
  std::vector<std::uint32_t> buffer = std::vector<std::uint32_t>(8 * 3, 0);

  [[nodiscard]] av::SourcePicture Source() const {
    return {.pixels = pixels, .pitch = kPitch, .view = {.left = 1, .top = 1, .width = 4, .height = 3}};
  }
};

void TestFirstFrame() {
  Fixture fixture;
  fixture.pixels.at(kPitch + 1) = 0xFFFF;  // the view's first pixel white
  av::FrameShadow shadow;
  Check(!shadow.Shows(0, fixture.Source()), kName, "a buffer never drawn doesn't show the view");
  const kms::LineRange drawn = shadow.Draw(0, fixture.Source(), fixture.buffer, 8);
  Check(drawn.first == 0 && drawn.count == 3, kName, "the first frame draws every line");
  Check(fixture.buffer.at(0) == 0xFFFFFFFF && fixture.buffer.at(1) == 0xFF000000, kName,
        "pixels in colour: white, then black, opaque");
  Check(shadow.Shows(0, fixture.Source()), kName, "then the buffer shows the view");
  Check(!shadow.Shows(1, fixture.Source()), kName, "the other buffer still doesn't");
}

void TestChangedLines() {
  Fixture fixture;
  av::FrameShadow shadow;
  shadow.Draw(0, fixture.Source(), fixture.buffer, 8);
  fixture.pixels.at(3 * kPitch + 2) = 0x001F;  // the view's last line changes
  const kms::LineRange drawn = shadow.Draw(0, fixture.Source(), fixture.buffer, 8);
  Check(drawn.first == 2 && drawn.count == 1, kName, "only the changed line is drawn again");
  Check(fixture.buffer.at(2 * 8 + 1) == 0xFF0000FF, kName, "in blue");
  const kms::LineRange none = shadow.Draw(0, fixture.Source(), fixture.buffer, 8);
  Check(none.count == 0, kName, "nothing changed: nothing drawn");
  fixture.pixels.at(kPitch + 1) = 0x07E0;  // the view's first line changes
  Check(!shadow.Shows(0, fixture.Source()), kName, "a buffer with a line that changed since no longer shows the view");
}

void TestInvalidate() {
  Fixture fixture;
  av::FrameShadow shadow;
  shadow.Draw(0, fixture.Source(), fixture.buffer, 8);
  shadow.Invalidate();
  Check(!shadow.Shows(0, fixture.Source()), kName, "invalidated: the buffer no longer counts as showing it");
  const kms::LineRange drawn = shadow.Draw(0, fixture.Source(), fixture.buffer, 8);
  Check(drawn.first == 0 && drawn.count == 3, kName, "and is drawn whole again");

  av::SourcePicture smaller = fixture.Source();
  smaller.view.height = 2;
  Check(!shadow.Shows(0, smaller), kName, "a view of another size is drawn whole");
}

}  // namespace

int main() {
  TestFirstFrame();
  TestChangedLines();
  TestInvalidate();
  return prvsly::test::Finish();
}
