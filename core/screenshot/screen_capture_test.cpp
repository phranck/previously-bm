//
// screen_capture_test.cpp
//
// Tests the copy of what a display shows (core/screenshot/screen_capture.hpp):
// a picture is copied only at the frame after it was asked for, a capture
// without a frame buffer, a size or a frame says which, a picture in place of
// the emulator's is what is copied, the pixels are the PPM without its
// header, two readers that wait at once share one copy, and a copy made
// after its reader gave up is no later reader's picture.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/screenshot/screen_capture.hpp"
#include "core/testing/allocation_failure.hpp"
#include "core/testing/check.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

namespace {

using prvsly::Capture;
using prvsly::CaptureResult;
using prvsly::ScreenCapture;
using prvsly::test::Check;
using prvsly::test::SetAllocationFailure;

constexpr const char *kName = "screen capture";
constexpr int kPitch = 4;                 ///< The test buffer's pixels a row.
constexpr int kRows = 2;                  ///< Its rows.
constexpr int kPitchBytes = kPitch * 2;   ///< Its bytes a row, two a pixel.
constexpr std::uint16_t kWhite = 0xFFFF;  ///< RGB565 white.
constexpr std::uint16_t kRed = 0xF800;    ///< RGB565 red.

/// A frame buffer of `kPitch` by `kRows`, black in its first row and white in its second.
constexpr std::array<std::uint16_t, kPitch * kRows> kPixels{0, 0, 0, 0, kWhite, kWhite, kWhite, kWhite};
/// A picture of one red pixel, shown in place of the emulator's.
constexpr std::array<std::uint16_t, 1> kDot{kRed};

/// The capture the waits below copy into; set by each test.
ScreenCapture *g_pCapture = nullptr;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the wait is a plain function, as the board's is
/// How often a wait was called; `0` at each test's start.
unsigned g_nWaits = 0;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): counted by the waits below

/** @brief A wait during which the emulator shows a frame. @param milliseconds How long. */
void WaitForAFrame(unsigned /*milliseconds*/) {
  ++g_nWaits;
  g_pCapture->Present();
}

/** @brief A wait during which the emulator shows nothing. @param milliseconds How long. */
void WaitForNothing(unsigned /*milliseconds*/) { ++g_nWaits; }

/**
 * @brief A capture over the test buffer, showing a part of it.
 * @param capture The capture.
 * @param area The part.
 */
void Show(ScreenCapture &capture, const prvsly::CaptureArea &area) {
  g_pCapture = &capture;
  g_nWaits = 0;
  capture.SetFrameBuffer({.pixels = kPixels.data(), .pitch_bytes = kPitchBytes, .rows = kRows});
  capture.SetView(area);
}

void TestAPictureIsCopiedAtTheNextFrame() {
  ScreenCapture capture;
  Show(capture, {.left = 1, .top = 1, .width = 2, .height = 1});
  const Capture taken = capture.Take(WaitForAFrame);
  const std::string_view header = "P6\n2 1\n255\n";
  Check(taken.result == CaptureResult::kTaken && taken.width == 2 && taken.height == 1 && g_nWaits == 1, kName, "a picture is taken at the frame after it was asked for");
  Check(taken.ppm.size() == header.size() + 6 && std::equal(header.begin(), header.end(), taken.ppm.begin()), kName, "as a PPM of the part shown");
  Check(taken.Pixels().size() == 6 && std::ranges::all_of(taken.Pixels(), [](unsigned char channel) { return channel == PRVSLY_PPM_CHANNEL_MAX; }), kName,
        "whose pixels, without the header, are the white row's");
}

void TestNothingIsCopiedUnasked() {
  ScreenCapture capture;
  Show(capture, {.left = 0, .top = 0, .width = 2, .height = 1});
  capture.Present();
  const Capture taken = capture.Take(WaitForNothing);
  Check(taken.result == CaptureResult::kNoFrame && taken.ppm.empty() && taken.Pixels().empty(), kName, "a frame shown before the picture was asked for is no picture");
  Check(g_nWaits == prvsly::kCaptureWaitMs / prvsly::kCapturePollMs, kName, "and the wait for one ends after its time");
}

void TestACopyMadeAfterItsReaderGaveUpIsNoPicture() {
  ScreenCapture capture;
  Show(capture, {.left = 0, .top = 0, .width = 2, .height = 1});
  Check(capture.Take(WaitForNothing).result == CaptureResult::kNoFrame, kName, "a reader whose frame does not come gives up");
  capture.Present();
  Check(capture.Take(WaitForNothing).result == CaptureResult::kNoFrame, kName,
        "the frame copied after it gave up, which is older than the next reader, is not that reader's picture");
  Check(capture.Take(WaitForAFrame).result == CaptureResult::kTaken, kName, "a reader whose frame comes gets it");
}

void TestWhatCannotBeCopiedSaysWhy() {
  ScreenCapture capture;
  g_pCapture = &capture;
  Check(capture.Take(WaitForAFrame).result == CaptureResult::kNoFrameBuffer, kName, "no picture before there is a frame buffer");
  Show(capture, {.left = 0, .top = 0, .width = 0, .height = 1});
  Check(capture.Take(WaitForAFrame).result == CaptureResult::kNoSize, kName, "none of a part with no width");
  Show(capture, {.left = 0, .top = 1, .width = 2, .height = kRows});
  Check(capture.Take(WaitForAFrame).result == CaptureResult::kNoFrame, kName, "none of a part that reaches past the last row");
}

void TestAPictureInPlaceOfTheEmulatorsIsCopied() {
  ScreenCapture capture;
  Show(capture, {.left = 0, .top = 0, .width = kPitch, .height = kRows});
  capture.SetReplacement({.pixels = kDot.data(), .width = 1, .height = 1, .border = 0});
  const Capture taken = capture.Take(WaitForAFrame);
  Check(taken.result == CaptureResult::kTaken && taken.width == 1 && taken.height == 1 && taken.Pixels().size() == 3 && taken.Pixels().front() == PRVSLY_PPM_CHANNEL_MAX &&
            taken.Pixels().back() == 0,
        kName, "a picture shown in place of the emulator's is copied whole");
  capture.SetReplacement({});
  Check(capture.Take(WaitForAFrame).width == kPitch, kName, "and the emulator's again once it goes");
}

/// What the reader that comes while another waits was given; set by `WaitWhileAnotherTakes()`.
Capture g_Meanwhile{};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the wait is a plain function, as the board's is
/// Whether that reader has come yet; `false` at each test's start.
bool g_bMeanwhileCame = false;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): as above

/** @brief A wait in which another task asks for a picture of its own, during whose wait the emulator shows a frame, and then shows nothing. @param milliseconds How long. */
void WaitWhileAnotherTakes(unsigned /*milliseconds*/) {
  ++g_nWaits;
  if (!g_bMeanwhileCame) {
    g_bMeanwhileCame = true;
    g_Meanwhile = g_pCapture->Take(WaitForAFrame);
  }
}

void TestTwoReadersAtOnceShareTheCopy() {
  ScreenCapture capture;
  Show(capture, {.left = 1, .top = 1, .width = 2, .height = 1});
  g_bMeanwhileCame = false;
  const Capture first = capture.Take(WaitWhileAnotherTakes);
  Check(g_Meanwhile.result == CaptureResult::kTaken && g_Meanwhile.width == 2, kName, "a reader that asks while another waits gets the frame copied for both");
  Check(first.result == CaptureResult::kTaken && g_nWaits == 2 && std::ranges::equal(first.Pixels(), g_Meanwhile.Pixels()), kName,
        "and the one that waited first gets the same copy at once, rather than waiting out its time for a frame nobody asks for");
  Check(capture.Take(WaitForNothing).result == CaptureResult::kNoFrame, kName, "once both have it, a new reader waits for a frame of its own");
}

void TestNoMemory() {
  SetAllocationFailure(true);
  ScreenCapture capture;
  Show(capture, {.left = 0, .top = 0, .width = 2, .height = 1});
  const Capture refused = capture.Take(WaitForAFrame);
  Check(refused.result == CaptureResult::kNoMemory && refused.ppm.empty() && refused.Pixels().empty(), kName, "a capture without buffer space reports no memory and no picture");
  SetAllocationFailure(false);
  Check(capture.Take(WaitForAFrame).result == CaptureResult::kTaken, kName, "and the next capture works once memory is available again");
}

void TestTheMachineHasOneCapture() { Check(&prvsly::TheScreenCapture() == &prvsly::TheScreenCapture(), kName, "the board and its readers share one capture"); }

}  // namespace

int main() {
  TestAPictureIsCopiedAtTheNextFrame();
  TestNothingIsCopiedUnasked();
  TestACopyMadeAfterItsReaderGaveUpIsNoPicture();
  TestWhatCannotBeCopiedSaysWhy();
  TestAPictureInPlaceOfTheEmulatorsIsCopied();
  TestTwoReadersAtOnceShareTheCopy();
  TestNoMemory();
  TestTheMachineHasOneCapture();
  return prvsly::test::Finish();
}
