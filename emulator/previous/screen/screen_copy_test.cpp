//
// screen_copy_test.cpp
//
// Tests the NeXT's display copied to a frame buffer
// (emulator/previous/screen/screen_copy.hpp): the four greys and the
// colours as RGB565, the lines of a machine that isn't a Turbo and of one
// that is, only the lines that changed copied, or only the lines marked as
// stored into without comparing any, everything when forced, after a reset
// or when the format changes, the rows something drew over when asked, a display that
// shows nothing blanked once, and video memory too short or a frame buffer
// too small left alone.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "emulator/previous/screen/screen_copy.hpp"
#include "core/testing/check.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

using prvsly::kNextScreenHeight;
using prvsly::kNextScreenWidth;
using prvsly::ScreenCopy;
using prvsly::test::Check;
using prvsly::VideoFormat;

constexpr std::size_t kPitch = 1200;                      ///< The test's frame buffer's pixels a line, more than shown.
constexpr std::size_t kGreyLine = 288;                    ///< A monochrome line's bytes on a machine that isn't a Turbo.
constexpr std::size_t kGreyTurboLine = 280;               ///< On a Turbo.
constexpr std::size_t kColorLine = 2304;                  ///< A colour line's bytes on a machine that isn't a Turbo.
constexpr std::size_t kDimensionLine = 4608;              ///< A NeXTdimension line's bytes, including its 32 hidden pixels.
constexpr std::size_t kVideoBytes = 0x400000;             ///< The video memory the test gives, enough for a NeXTdimension.
constexpr std::uint16_t kWhite = 0xFFFF;                  ///< White, RGB565.
constexpr std::uint16_t kLightGrey = 0xAD55;              ///< The NeXT's light grey, 0xAA on 8 bits.
constexpr std::uint16_t kDarkGrey = 0x52AA;               ///< Its dark grey, 0x55.
constexpr std::uint16_t kBlack = 0x0000;                  ///< Black.
constexpr std::uint16_t kMarker = 0x1234;                 ///< A pixel no copy writes.
constexpr std::size_t kOverlayLines = 28;                 ///< The lines at the bottom something draws over.
constexpr VideoFormat kGrey{.color = false, .turbo = false};
constexpr VideoFormat kGreyTurbo{.color = false, .turbo = true};
constexpr VideoFormat kColor{.color = true, .turbo = false};
constexpr VideoFormat kDimension{.turbo = true, .dimension = true};

/** @brief A frame buffer and video memory for one test. */
struct Machine {
  std::vector<std::uint16_t> frame = std::vector<std::uint16_t>(kPitch * kNextScreenHeight, kMarker);  ///< The frame buffer.
  std::vector<std::uint8_t> video = std::vector<std::uint8_t>(kVideoBytes, 0);                        ///< The video memory.
  ScreenCopy copy;  ///< What copies one to the other.

  Machine() { copy.Attach(frame, kPitch); }

  /**
   * @brief A pixel of the frame buffer.
   * @param x Its column.
   * @param y Its line.
   * @return The pixel.
   */
  [[nodiscard]] std::uint16_t Pixel(std::size_t x, std::size_t y) const { return frame.at((y * kPitch) + x); }

  /**
   * @brief Writes the marker over a pixel.
   * @param x Its column.
   * @param y Its line.
   */
  void Mark(std::size_t x, std::size_t y) { frame.at((y * kPitch) + x) = kMarker; }

  /** @brief Writes the marker over the first pixel of every line. */
  void MarkLines() {
    for (std::size_t y = 0; y < kNextScreenHeight; ++y) {
      Mark(0, y);
    }
  }

  /**
   * @brief The lines converted since `MarkLines()`: those whose first pixel
   *        is no longer the marker.
   * @return How many, from `0` to `kNextScreenHeight`.
   */
  [[nodiscard]] std::size_t Converted() const {
    std::size_t converted = 0;
    for (std::size_t y = 0; y < kNextScreenHeight; ++y) {
      converted += Pixel(0, y) != kMarker ? 1 : 0;
    }
    return converted;
  }
};

void TestGreys() {
  const char *name = "greys";
  Machine machine;
  machine.video.at(0) = 0x1B;  // the four greys, 0 to 3, the first in the top bits
  machine.video.at(1) = 0xFF;
  Check(machine.copy.Copy(machine.video, kGrey, false), name, "the first copy copies");
  Check(machine.Pixel(0, 0) == kWhite && machine.Pixel(1, 0) == kLightGrey && machine.Pixel(2, 0) == kDarkGrey &&
            machine.Pixel(3, 0) == kBlack,
        name, "grey 0 is white and 3 black, with the light and dark grey between");
  Check(machine.Pixel(4, 0) == kBlack && machine.Pixel(8, 0) == kWhite, name, "four pixels a byte");
  Check(machine.Pixel(kNextScreenWidth, 0) == kMarker, name, "the frame buffer past the display is left alone");
}

void TestColors() {
  const char *name = "colours";
  Machine machine;
  const std::vector<std::uint8_t> words{0xF0, 0x0F, 0x0F, 0x0F, 0x00, 0xFF, 0xFF, 0xF0};
  std::copy(words.begin(), words.end(), machine.video.begin());
  (void)machine.copy.Copy(machine.video, kColor, false);
  Check(machine.Pixel(0, 0) == 0xF800 && machine.Pixel(1, 0) == 0x07E0 && machine.Pixel(2, 0) == 0x001F &&
            machine.Pixel(3, 0) == kWhite,
        name, "red, green and blue, big endian, the low 4 bits not shown");
}

void TestLines() {
  const char *name = "lines";
  Machine machine;
  machine.video.at(kGreyLine) = 0xFF;  // line 1's first byte on a machine that isn't a Turbo
  (void)machine.copy.Copy(machine.video, kGrey, false);
  Check(machine.Pixel(0, 1) == kBlack && machine.Pixel(0, 0) == kWhite, name,
        "a line holds 32 pixels more than shown on a machine that isn't a Turbo");
  (void)machine.copy.Copy(machine.video, kGreyTurbo, false);
  constexpr std::size_t kPixelsPerByte = 4;
  Check(machine.Pixel(0, 1) == kWhite && machine.Pixel((kGreyLine - kGreyTurboLine) * kPixelsPerByte, 1) == kBlack, name,
        "and none more on a Turbo, where that byte is line 1's ninth");
  Machine color;
  color.video.at(kColorLine) = 0xFF;
  (void)color.copy.Copy(color.video, kColor, false);
  Check(color.Pixel(0, 1) != kBlack && color.Pixel(0, 0) == kBlack, name, "and so for colour");
}

void TestDimension() {
  const char *name = "dimension";
  Machine machine;
  machine.video.at(0) = 0xFF;
  machine.video.at(5) = 0xFF;
  machine.video.at(10) = 0xFF;
  machine.video.at(3) = 0;
  for (std::size_t index = 12; index < 16; ++index) {
    machine.video.at(index) = 0xFF;
  }
  machine.video.at(kDimensionLine) = 0xFF;
  machine.video.at(kDimensionLine + 1) = 0xFF;
  machine.video.at(kDimensionLine + 2) = 0xFF;
  Check(machine.copy.Copy(machine.video, kDimension, false), name, "the first dimension copy copies");
  Check(machine.Pixel(0, 0) == 0x001F && machine.Pixel(1, 0) == 0x07E0 && machine.Pixel(2, 0) == 0xF800 && machine.Pixel(3, 0) == kWhite,
        name, "blue, green and red come in that order and alpha is ignored");
  Check(machine.Pixel(0, 1) == kWhite && machine.Pixel(kNextScreenWidth, 0) == kMarker,
        name, "the second line starts after 4608 bytes and only visible pixels are written");
  machine.Mark(0, 0);
  Check(!machine.copy.Copy(machine.video, kDimension, false) && machine.Pixel(0, 0) == kMarker, name, "an unchanged frame is not copied again");
  Check(machine.copy.Copy({}, kDimension, false) && machine.Pixel(0, 0) == kBlack, name, "a disabled dimension source blanks once");
  const std::vector<std::uint8_t> short_video(kDimensionLine * (kNextScreenHeight - 1));
  machine.Mark(0, 0);
  Check(!machine.copy.Copy(short_video, kDimension, true) && machine.Pixel(0, 0) == kMarker, name, "a short dimension source is refused");
}

void TestStoredRows() {
  const char *name = "stored rows";
  constexpr std::size_t kFirstStored = 10;   // a line the test stores into
  constexpr std::size_t kSecondStored = 20;  // another one
  constexpr std::size_t kPending = 7;        // a line marked while every line is converted anyway
  constexpr std::size_t kStoredLines = 2;    // the lines stored into: kFirstStored and kSecondStored
  constexpr std::uint8_t kFullBlue = 0xFF;   // a pixel's blue byte at its brightest
  constexpr std::uint16_t kBlue = 0x001F;    // that pixel, RGB565
  Machine machine;
  prvsly::ScreenRowMarks stored;
  machine.MarkLines();
  Check(machine.copy.Copy(machine.video, kDimension, false, &stored) && machine.Converted() == kNextScreenHeight, name,
        "the first copy converts every line, marked or not");
  machine.MarkLines();
  Check(!machine.copy.Copy(machine.video, kDimension, false, &stored) && machine.Converted() == 0, name,
        "an unchanged picture converts no line");
  machine.video.at(kFirstStored * kDimensionLine) = kFullBlue;
  machine.video.at(kSecondStored * kDimensionLine) = kFullBlue;
  Check(!machine.copy.Copy(machine.video, kDimension, false, &stored) && machine.Converted() == 0, name,
        "a line without a mark is not compared");
  stored.Set(kFirstStored);
  stored.Set(kSecondStored);
  Check(machine.copy.Copy(machine.video, kDimension, false, &stored) && machine.Converted() == kStoredLines &&
            machine.Pixel(0, kFirstStored) == kBlue && machine.Pixel(0, kSecondStored) == kBlue,
        name, "the marked lines convert, exactly those");
  machine.MarkLines();
  Check(!machine.copy.Copy(machine.video, kDimension, false, &stored) && machine.Converted() == 0, name,
        "and once, their marks taken");
  stored.Set(kPending);
  machine.copy.Invalidate();
  Check(machine.copy.Copy(machine.video, kDimension, false, &stored) && machine.Converted() == kNextScreenHeight, name,
        "after a reset every line converts");
  machine.MarkLines();
  Check(!machine.copy.Copy(machine.video, kDimension, false, &stored) && machine.Converted() == 0, name,
        "and takes the marks it found, so the next copy converts none");
  Check(machine.copy.Copy(machine.video, kDimension, true, &stored) && machine.Converted() == kNextScreenHeight, name,
        "forced, every line converts");
  machine.MarkLines();
  Check(machine.copy.Copy(machine.video, kDimension, false) && machine.Converted() == kNextScreenHeight, name,
        "and so does the first copy that compares after one with marks");
  machine.MarkLines();
  Check(machine.copy.Copy(machine.video, kDimension, false, &stored) && machine.Converted() == kNextScreenHeight, name,
        "and the first with marks after one that compares");
}

void TestChanges() {
  const char *name = "changes";
  Machine machine;
  (void)machine.copy.Copy(machine.video, kGrey, false);
  machine.Mark(0, 0);
  machine.Mark(0, 5);
  Check(!machine.copy.Copy(machine.video, kGrey, false) && machine.Pixel(0, 0) == kMarker, name,
        "nothing changed, nothing is copied");
  machine.video.at(5 * kGreyLine) = 0xC0;
  Check(machine.copy.Copy(machine.video, kGrey, false) && machine.Pixel(0, 5) == kBlack && machine.Pixel(0, 0) == kMarker,
        name, "only the line that changed is copied");
  Check(machine.copy.Copy(machine.video, kGrey, true) && machine.Pixel(0, 0) == kWhite, name, "forced, all of it is");
  machine.Mark(0, 0);
  (void)machine.copy.Copy(machine.video, kGreyTurbo, false);
  Check(machine.Pixel(0, 0) == kWhite, name, "and when the format changes");
  machine.Mark(0, 0);
  machine.copy.Invalidate();
  (void)machine.copy.Copy(machine.video, kGreyTurbo, false);
  Check(machine.Pixel(0, 0) == kWhite, name, "and after a reset");
}

void TestRedrawn() {
  const char *name = "redrawn";
  Machine machine;
  (void)machine.copy.Copy(machine.video, kGrey, false);
  machine.Mark(0, kNextScreenHeight - 1);
  machine.Mark(0, kNextScreenHeight - kOverlayLines);
  machine.Mark(0, kNextScreenHeight - kOverlayLines - 1);
  machine.copy.RedrawRows(kNextScreenHeight - kOverlayLines, kOverlayLines);
  Check(machine.copy.Copy(machine.video, kGrey, false), name, "the overlay's lines are copied when asked");
  Check(machine.Pixel(0, kNextScreenHeight - 1) == kWhite &&
            machine.Pixel(0, kNextScreenHeight - kOverlayLines) == kWhite &&
            machine.Pixel(0, kNextScreenHeight - kOverlayLines - 1) == kMarker,
        name, "those and no others");
  machine.Mark(0, kNextScreenHeight - 1);
  (void)machine.copy.Copy(machine.video, kGrey, false);
  Check(machine.Pixel(0, kNextScreenHeight - 1) == kMarker, name, "once");
  machine.Mark(0, kOverlayLines - 1);
  machine.Mark(0, kOverlayLines);
  machine.Mark(0, 0);
  machine.copy.RedrawRows(1, kOverlayLines - 1);
  (void)machine.copy.Copy(machine.video, kGrey, false);
  Check(machine.Pixel(0, kOverlayLines - 1) == kWhite && machine.Pixel(0, kOverlayLines) == kMarker && machine.Pixel(0, 0) == kMarker,
        name, "rows near the top too, from the first asked for");
  machine.Mark(0, kNextScreenHeight - 1);
  machine.copy.RedrawRows(kNextScreenHeight - 1, kOverlayLines);
  (void)machine.copy.Copy(machine.video, kGrey, false);
  Check(machine.Pixel(0, kNextScreenHeight - 1) == kWhite, name, "and rows reaching past the foot are cut at it");
}

void TestBlank() {
  const char *name = "blank";
  Machine machine;
  (void)machine.copy.Copy(machine.video, kGrey, false);
  Check(machine.copy.Copy({}, kGrey, false) && machine.Pixel(0, 0) == kBlack, name, "a display showing nothing is blanked");
  machine.Mark(0, 0);
  Check(!machine.copy.Copy({}, kGrey, false) && machine.Pixel(0, 0) == kMarker, name, "once");
  Check(machine.copy.Copy({}, kGrey, true) && machine.Pixel(0, 0) == kBlack, name, "and again when forced");
  Check(machine.copy.Copy(machine.video, kGrey, false) && machine.Pixel(0, 0) == kWhite, name,
        "and copied whole once it shows something");
}

void TestTooSmall() {
  const char *name = "too small";
  Machine machine;
  const std::vector<std::uint8_t> short_video(kGreyLine * (kNextScreenHeight - 1));
  Check(!machine.copy.Copy(short_video, kGrey, true) && machine.Pixel(0, 0) == kMarker, name,
        "video memory too short is left alone");
  std::vector<std::uint16_t> small(kPitch * (kNextScreenHeight - 1), kMarker);
  machine.copy.Attach(small, kPitch);
  Check(!machine.copy.Copy(machine.video, kGrey, true) && small.at(0) == kMarker, name, "and so is a frame buffer too small");
  machine.copy.Attach(machine.frame, kNextScreenWidth - 1);
  Check(!machine.copy.Copy(machine.video, kGrey, true), name, "or one whose lines are too short");
}

}  // namespace

int main() {
  TestGreys();
  TestColors();
  TestLines();
  TestDimension();
  TestStoredRows();
  TestChanges();
  TestRedrawn();
  TestBlank();
  TestTooSmall();
  return prvsly::test::Finish();
}
