/**
 * @file screen_capture_threads_test.cpp
 * @brief Tests the copy of what a display shows (`core/screenshot/screen_capture.hpp`)
 *        with one thread as the emulator, which draws and shows frames, and one
 *        as the admin, which asks for pictures.
 *
 * The emulator's thread fills its frame buffer with one color a frame and
 * shows it, over and over, changing the part shown now and then; the admin's
 * thread asks for a thousand pictures. Every picture has to be one frame's,
 * all its pixels of one color, and of the size of a part that was shown. Built
 * with ThreadSanitizer, which reports any data race between the two.
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/screenshot/screen_capture.hpp"
#include "core/testing/check.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <thread>

namespace {

using prvsly::Capture;
using prvsly::CaptureResult;
using prvsly::ScreenCapture;

/// The frame buffer's pixels a row: `8`.
constexpr int kPitch = 8;
/// Its rows: `4`.
constexpr int kRows = 4;
/// Its bytes a row, two a pixel.
constexpr int kPitchBytes = kPitch * 2;
/// The pictures the admin's thread asks for: `1000`.
constexpr unsigned kPictures = 1000;
/// Every how many frames the part shown changes between the whole buffer and its top half: every `7`th.
constexpr unsigned kViewEvery = 7;
/// The RGB565 colors a frame may be, which the frame's number picks: `0xF800`, red, `0x07E0`, green, `0x001F`, blue, and `0xFFFF`, white.
constexpr std::array<std::uint16_t, 4> kColors{0xF800, 0x07E0, 0x001F, 0xFFFF};

/// The capture both threads share; `ScreenCapture::Take()`'s wait is a plain function, as the board's is.
ScreenCapture s_Capture;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): see above

/// The frames the emulator's thread has shown, counted after each `ScreenCapture::Present()`; `0` at the start. The admin's wait watches it to know the emulator has run.
std::atomic<unsigned> s_Shown{0};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the wait is a plain function, as above

/**
 * @brief The admin's wait: it lets the emulator's thread run until it has shown another frame, for at most `milliseconds`.
 *
 * `ScreenCapture::Take()` gives up after `kCaptureWaitMs` worth of these waits, as on the Pi, where each lets the emulator run that long. A wait that only yielded would give up after that many yields, which pass before the emulator's thread runs at all on a busy machine.
 * @param milliseconds How long the wait lasts at most in real time, `kCapturePollMs`.
 */
void LetTheEmulatorRun(unsigned milliseconds) {
  const unsigned shown = s_Shown.load(std::memory_order_acquire);
  const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(milliseconds);
  while (s_Shown.load(std::memory_order_acquire) == shown && std::chrono::steady_clock::now() < until) {
    std::this_thread::yield();
  }
}

/**
 * @brief Whether a picture is one frame's, of a size a part shown has.
 * @param picture The picture.
 * @return `true` where it was taken, is the whole buffer or its top half, and every pixel is the first one's.
 */
bool WholeFrame(const Capture &picture) {
  if (picture.result != CaptureResult::kTaken || picture.width != kPitch || (picture.height != kRows && picture.height != kRows / 2)) {
    return false;
  }
  const std::span<const unsigned char> pixels = picture.Pixels();
  for (std::size_t index = PRVSLY_PPM_BYTES_PER_PIXEL; index < pixels.size(); ++index) {
    if (pixels[index] != pixels[index % PRVSLY_PPM_BYTES_PER_PIXEL]) {  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): the loop keeps the index inside
      return false;
    }
  }
  return true;
}

}  // namespace

/**
 * @brief Shows frames on one thread and takes pictures on another, and checks every picture.
 * @return The check framework's result.
 */
int main() {
  std::array<std::uint16_t, static_cast<std::size_t>(kPitch) * kRows> frame{};
  std::atomic<bool> done{false};
  s_Capture.SetFrameBuffer({.pixels = frame.data(), .pitch_bytes = kPitchBytes, .rows = kRows});
  s_Capture.SetView({.left = 0, .top = 0, .width = kPitch, .height = kRows});
  std::thread emulator([&frame, &done] {
    for (unsigned number = 0; !done.load(std::memory_order_acquire); ++number) {
      frame.fill(kColors.at(number % kColors.size()));
      if (number % kViewEvery == 0) {
        s_Capture.SetView({.left = 0, .top = 0, .width = kPitch, .height = (number / kViewEvery) % 2 == 0 ? kRows : kRows / 2});
      }
      s_Capture.Present();
      s_Shown.fetch_add(1, std::memory_order_release);
    }
  });
  bool every_picture_whole = true;
  for (unsigned picture = 0; picture < kPictures; ++picture) {
    every_picture_whole = every_picture_whole && WholeFrame(s_Capture.Take(LetTheEmulatorRun));
  }
  done.store(true, std::memory_order_release);
  emulator.join();
  prvsly::test::Check(every_picture_whole, "screen capture threads", "1000 pictures taken while another thread shows frames are each one frame's, whole");
  return prvsly::test::Finish();
}
