/**
 * @file framebuffer_screen_test.cpp
 * @brief Tests allocation failure, drawing, layout and timing in the firmware framebuffer adapter.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/picture/framebuffer_screen.hpp"
#include "boards/raspberry-pi/picture/device_memory.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "core/testing/allocation_failure.hpp"
#include "core/testing/check.hpp"

#include <circle/bcmpropertytags.h>
#include <circle/sched/scheduler.h>
#include <circle/timer.h>

#include <array>
#include <cstddef>
#include <cstdint>

namespace {

/// Fill calls observed by the device-memory double.
unsigned g_nFillCalls = 0;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): recorded for the assertions below
/// The last word passed to the fill double.
std::uint64_t g_LastFillWord = 0;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): as above
/// Row copies observed by the device-memory double.
unsigned g_nCopyCalls = 0;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): as above
/// The last copy destination's bytes.
std::size_t g_LastDestinationSize = 0;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): as above
/// The last copy source's bytes.
std::size_t g_LastSourceSize = 0;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): as above
/// The last copy's OR mask.
std::uint64_t g_LastCopyOrMask = 0;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): as above

/** @brief Resets the drawing observations. */
void ResetDrawing() {
  g_nFillCalls = 0;
  g_LastFillWord = 0;
  g_nCopyCalls = 0;
  g_LastDestinationSize = 0;
  g_LastSourceSize = 0;
  g_LastCopyOrMask = 0;
}

}  // namespace

namespace av {

/**
 * @brief Records a row copy without accessing the framebuffer's fake address.
 * @param destination The fake framebuffer row.
 * @param source The row that would be copied.
 * @param or_mask The mask that would be applied.
 */
void CopyToDevice(std::span<std::byte> destination, std::span<std::byte> source, std::uint64_t or_mask) {
  ++g_nCopyCalls;
  g_LastDestinationSize = destination.size();
  g_LastSourceSize = source.size();
  g_LastCopyOrMask = or_mask;
}

/**
 * @brief Records a fill without accessing the framebuffer's fake address.
 * @param destination The fake framebuffer bytes.
 * @param word The word that would be stored.
 */
void FillDevice(std::span<std::byte> destination, std::uint64_t word) {
  static_cast<void>(destination);
  ++g_nFillCalls;
  g_LastFillWord = word;
}

}  // namespace av

namespace prvsly {

/** @brief Discards the test-double log line. */
LogLine::~LogLine() {}

}  // namespace prvsly

namespace {

using av::FramebufferScreen;
using av::SourcePicture;
using prvsly::test::Check;
using prvsly::test::SetAllocationFailure;

constexpr const char *kName = "framebuffer screen";
constexpr kms::Size kDisplay{.width = 640, .height = 480};
constexpr av::ViewRequest kViewRequest{.view_height = 2};
constexpr av::ViewRect kView{.width = 2, .height = 2};
constexpr unsigned kViewPitch = 2;
constexpr std::array<std::uint16_t, kViewPitch * 2> kSourcePixels{0xF800, 0x07E0, 0x001F, 0xFFFF};
constexpr std::uint64_t kOpaqueBlackPair = 0xFF000000FF000000ULL;
constexpr std::uint64_t kFirstVsync = 1'000'000;
constexpr std::uint64_t kSecondVsync = 1'005'000;
constexpr std::uint64_t kEarlyThirdVsync = 1'005'100;
constexpr std::uint64_t kLaterVsync = 1'007'100;
constexpr std::uint64_t kLastVsync = 1'007'200;

/** @brief Resets allocation, firmware, clock and drawing state. */
void ResetDoubles() {
  SetAllocationFailure(false);
  framebuffer_test::g_Behavior = {};
  framebuffer_test::g_pLastCreated = nullptr;
  framebuffer_test::g_DisplayTag = {};
  CTimer::SetTicks(0);
  CScheduler::Get()->Reset();
  ResetDrawing();
}

/**
 * @brief Provides a two-pixel source with two different rows.
 * @return The source picture used by the drawing tests.
 */
SourcePicture TestSource() { return {.pixels = kSourcePixels, .pitch = kViewPitch, .view = kView}; }

/**
 * @brief Initializes a screen and checks that it succeeded.
 * @param screen The screen under test.
 * @return `true` when initialization succeeded and the test can continue.
 */
bool Initialize(FramebufferScreen &screen) {
  const bool initialized = screen.Initialize(kDisplay);
  Check(initialized, kName, "a framebuffer with the configured geometry initializes");
  return initialized;
}

/** @brief Reports a failed framebuffer allocation instead of throwing. */
void TestFramebufferAllocationFailure() {
  ResetDoubles();
  SetAllocationFailure(true);
  FramebufferScreen screen;
  Check(!screen.Initialize(kDisplay), kName, "a framebuffer that cannot be allocated reports failure");
  SetAllocationFailure(false);
}

/** @brief Leaves a defined empty placement when line or column allocation fails. */
void TestLineAndColumnAllocationFailure() {
  ResetDoubles();
  FramebufferScreen screen;
  if (!Initialize(screen)) {
    return;
  }
  SetAllocationFailure(true);
  const av::Placement placement = screen.Place(kViewRequest, kView);
  Check(placement.width == 0 && placement.height == 0 && screen.Where().width == 0 && screen.Where().height == 0, kName,
        "failed line or column buffers leave an empty placement and no picture");
  ResetDrawing();
  screen.DrawSharp(TestSource());
  Check(g_nCopyCalls == 0, kName, "and no line reaches the display without those buffers");
  SetAllocationFailure(false);
}

/** @brief Reports firmware refusal and unusable geometry without dereferencing a framebuffer. */
void TestFirmwareFailures() {
  ResetDoubles();
  framebuffer_test::g_Behavior.initialize = false;
  FramebufferScreen refused;
  Check(!refused.Initialize(kDisplay), kName, "a firmware that refuses both depths reports failure");
  ResetDoubles();
  FramebufferScreen empty;
  Check(!empty.Initialize({.width = 0, .height = 0}), kName, "a zero-sized framebuffer is not taken");
}

/** @brief Checks reported display dimensions and falls back for invalid or missing answers. */
void TestDisplaySizeIsSanityChecked() {
  ResetDoubles();
  framebuffer_test::g_DisplayTag = {.width = 800, .height = 600, .present = true};
  const kms::Size reported = av::QueryDisplaySize();
  Check(reported.width == 800 && reported.height == 600, kName, "believable firmware dimensions are used");
  framebuffer_test::g_DisplayTag = {.width = 1, .height = 1, .present = true};
  const kms::Size unbelievable = av::QueryDisplaySize();
  Check(unbelievable.width == kDisplay.width && unbelievable.height == kDisplay.height, kName, "dimensions outside the limits fall back to 640 by 480");
  framebuffer_test::g_DisplayTag = {.width = 800, .height = 600, .present = false};
  const kms::Size missing = av::QueryDisplaySize();
  Check(missing.width == kDisplay.width && missing.height == kDisplay.height, kName, "a missing answer uses the same default");
}

/** @brief Draws an RGB565 picture, clears both pages and flips their offsets. */
void TestSharp16PictureAndPages() {
  ResetDoubles();
  FramebufferScreen screen;
  if (!Initialize(screen)) {
    return;
  }
  Check(screen.Depth() == FramebufferScreen::kRgb565Depth && screen.Size().width == kDisplay.width && screen.Size().height == kDisplay.height, kName,
        "the first available depth is RGB565 at the requested size");
  const std::size_t page_words = std::size_t{screen.Size().height} * screen.Pitch() / sizeof(std::uint32_t);
  Check(screen.Pitch() == 1280 && screen.Memory().size() == 2 * page_words, kName, "the pitch and both pages are exposed as 32-bit words");
  Check(g_nFillCalls == 2 && g_LastFillWord == 0, kName, "initialization clears both RGB565 pages to black");

  ResetDrawing();
  const av::Placement placement = screen.Place(kViewRequest, kView);
  Check(placement.width > 0 && placement.height == kDisplay.height && placement.whole_multiple && screen.Where().width == placement.width, kName,
        "layout produces a whole-multiple picture and stores its placement");
  Check(g_nFillCalls == 2, kName, "placing the picture clears both pages again");
  ResetDrawing();
  const SourcePicture source = TestSource();
  screen.DrawSharp(source);
  Check(g_nCopyCalls == placement.height && g_LastSourceSize == std::size_t{placement.width} * sizeof(std::uint16_t), kName,
        "every display row is copied from a 16-bit line of the placed width");
  Check(g_LastDestinationSize == std::size_t{screen.Pitch()} - std::size_t{placement.left} * sizeof(std::uint16_t) && g_LastCopyOrMask == 0, kName,
        "and each row starts at its aligned left edge without an OR mask");

  CBcmFrameBuffer *framebuffer = framebuffer_test::g_pLastCreated;
  Check(framebuffer != nullptr, kName, "the framebuffer double remains owned by the screen");
  if (framebuffer == nullptr) {
    return;
  }
  screen.Flip(false);
  Check(framebuffer->VirtualY() == screen.Size().height && framebuffer->VerticalSyncs() == 0, kName, "a double-buffered flip selects the other page without waiting");
  screen.Flip(true);
  Check(framebuffer->VirtualY() == 0 && framebuffer->VerticalSyncs() == 1, kName, "and the next flip selects the first page after a vertical sync");
}

/** @brief Falls back to ARGB and converts every drawn row to 32 bits. */
void TestSharp32Picture() {
  ResetDoubles();
  framebuffer_test::g_Behavior.depth16 = false;
  FramebufferScreen screen;
  if (!Initialize(screen)) {
    return;
  }
  Check(screen.Depth() == FramebufferScreen::kArgbDepth, kName, "refused RGB565 falls back to 32-bit ARGB");
  Check(g_nFillCalls == 2 && g_LastFillWord == kOpaqueBlackPair, kName, "both 32-bit pages are cleared to opaque black");
  const av::Placement placement = screen.Place(kViewRequest, kView);
  ResetDrawing();
  screen.DrawSharp(TestSource());
  Check(g_nCopyCalls == placement.height && g_LastSourceSize == std::size_t{placement.width} * sizeof(std::uint32_t), kName,
        "every display row is converted into a 32-bit line of the placed width");
}

/** @brief Uses one page when the firmware provides no second one. */
void TestSinglePage() {
  ResetDoubles();
  framebuffer_test::g_Behavior.pages = 1;
  FramebufferScreen screen;
  if (!Initialize(screen)) {
    return;
  }
  const std::size_t page_words = std::size_t{screen.Size().height} * screen.Pitch() / sizeof(std::uint32_t);
  Check(screen.Memory().size() == page_words, kName, "only the firmware's one page is exposed");
  ResetDrawing();
  screen.Clear();
  Check(g_nFillCalls == 1, kName, "and only that page is cleared");
  const av::Placement placement = screen.Place(kViewRequest, kView);
  ResetDrawing();
  screen.DrawSharp(TestSource());
  Check(g_nCopyCalls == placement.height, kName, "drawing uses the one page for every row");
  CBcmFrameBuffer *framebuffer = framebuffer_test::g_pLastCreated;
  Check(framebuffer != nullptr, kName, "the one-page framebuffer double is available");
  if (framebuffer == nullptr) {
    return;
  }
  screen.Flip(false);
  Check(framebuffer->VirtualY() == 0 && framebuffer->VerticalSyncs() == 0, kName, "a single-page flip changes no vertical offset");
  screen.Flip(true);
  Check(framebuffer->VirtualY() == 0 && framebuffer->VerticalSyncs() == 1, kName, "but it can still wait for a vertical sync");
}

/** @brief Yields before a due vertical blank and keeps the shortest observed period. */
void TestVsyncScheduling() {
  ResetDoubles();
  FramebufferScreen screen;
  if (!Initialize(screen)) {
    return;
  }
  CBcmFrameBuffer *framebuffer = framebuffer_test::g_pLastCreated;
  Check(framebuffer != nullptr, kName, "the timing test has a framebuffer double");
  if (framebuffer == nullptr) {
    return;
  }
  CScheduler *scheduler = CScheduler::Get();
  const auto flip_at = [&screen, framebuffer, scheduler](std::uint64_t ticks, unsigned expected_yields, unsigned expected_syncs) {
    CTimer::SetTicks(ticks);
    screen.Flip(true);
    Check(scheduler->Yields() == expected_yields && framebuffer->VerticalSyncs() == expected_syncs, kName,
          "the wait yields only while the next vertical blank is still far enough away");
  };
  flip_at(kFirstVsync, 0, 1);
  flip_at(kSecondVsync, 0, 2);
  flip_at(kEarlyThirdVsync, 2, 3);
  flip_at(kLaterVsync, 2, 4);
  flip_at(kLastVsync, 2, 5);
}

}  // namespace

int main() {
  TestFramebufferAllocationFailure();
  TestLineAndColumnAllocationFailure();
  TestFirmwareFailures();
  TestDisplaySizeIsSanityChecked();
  TestSharp16PictureAndPages();
  TestSharp32Picture();
  TestSinglePage();
  TestVsyncScheduling();
  return prvsly::test::Finish();
}
