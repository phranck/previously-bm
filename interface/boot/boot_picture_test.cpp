//
// boot_picture_test.cpp
//
// Tests the boot screen drawn (interface/boot/boot_picture.hpp): the
// gradient #232323 behind the device and #111111 at the corners, dithered so
// its mean is its color; a part all shown in its own color, not shown as the
// gradient alone, half shown between the two, transparent where it has no
// opacity; a part drawn again over itself the same as drawn once, so a fade
// leaves no seam; and a part outside the picture or of the wrong size cut or
// left out.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/boot/boot_picture.hpp"
#include "core/memory/span_at.hpp"
#include "core/picture/rgb565.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace {

using prvsly::boot::Backdrop;
using prvsly::boot::Box;
using prvsly::boot::Device;
using prvsly::boot::DrawBackdrop;
using prvsly::boot::DrawPart;
using prvsly::boot::Part;
using prvsly::test::Check;

/// The picture's columns and rows.
constexpr int kColumns = 64;
constexpr int kRows = 48;
/// The side of the block of places the dithering covers once: `8`.
constexpr int kBlock = 8;
/// The part's side: `8`.
constexpr int kSide = 8;
/// The part's pixels: `64`.
constexpr std::size_t kPartPixels = static_cast<std::size_t>(kSide) * kSide;
/// A fine channel at full.
constexpr std::uint16_t kFull = 0xFF00;

/** @brief A picture and a canvas over it. */
struct Picture {
  /// Its pixels, RGB565, row after row; black at the start.
  std::array<std::uint16_t, static_cast<std::size_t>(kColumns) * kRows> pixels{};
  /// A canvas over them.
  prvsly::nextstep::Canvas canvas{pixels, {.width = kColumns, .height = kRows, .pitch = kColumns}};

  Picture() = default;                           ///< Black.
  Picture(const Picture &) = delete;             ///< Its canvas points at its own pixels.
  Picture &operator=(const Picture &) = delete;  ///< Likewise.
  Picture(Picture &&) = delete;                  ///< Likewise.
  Picture &operator=(Picture &&) = delete;       ///< Likewise.
  ~Picture() = default;                          ///< Nothing to give back.

  /**
   * @brief One pixel.
   * @param column Its column, inside the picture.
   * @param row Its row, inside the picture.
   * @return The pixel, RGB565.
   */
  [[nodiscard]] std::uint16_t At(int column, int row) const {
    return prvsly::At(std::span{pixels}, (static_cast<std::size_t>(row) * kColumns) + static_cast<std::size_t>(column));
  }

  /**
   * @brief Red's levels averaged over a block of 8 by 8 places.
   * @param left The block's first column.
   * @param top Its first row.
   * @return The mean level, `0` to `31`.
   */
  [[nodiscard]] double MeanRed(int left, int top) const {
    double sum = 0.0;
    for (int row = top; row < top + kBlock; ++row) {
      for (int column = left; column < left + kBlock; ++column) {
        sum += static_cast<double>((std::uint32_t{At(column, row)} >> av::rgb565::kRedShift) & av::rgb565::kRedMax);
      }
    }
    return sum / static_cast<double>(kBlock * kBlock);
  }
};

/**
 * @brief The picture's gradient, its middle where a cube of the part's size
 *        stands.
 * @return The gradient, prepared.
 */
Backdrop PreparedBackdrop() {
  Backdrop backdrop;
  const bool prepared =
      backdrop.Prepare(prvsly::boot::LayOut({.width = kColumns, .height = kRows}, Device::Cube, {.width = kSide, .height = kSide}, {}));
  Check(prepared, "boot picture", "the gradient is prepared");
  return backdrop;
}

/**
 * @brief A part of one color.
 * @param pixel Its every pixel, premultiplied.
 * @return Its pixels.
 */
std::array<av::FinePixel, kPartPixels> PartOf(av::FinePixel pixel) {
  std::array<av::FinePixel, kPartPixels> pixels{};
  pixels.fill(pixel);
  return pixels;
}

/**
 * @brief The gradient under a box of the part's size.
 * @param backdrop The gradient.
 * @param box The box, `kSide` by `kSide`.
 * @return Its colors.
 */
std::array<av::FineColor, kPartPixels> UnderOf(const Backdrop &backdrop, const Box &box) {
  std::array<av::FineColor, kPartPixels> under{};
  prvsly::boot::BackdropUnder(backdrop, box, under);
  return under;
}

/// Opaque white, premultiplied.
constexpr av::FinePixel kWhite{.color = {.red = kFull, .green = kFull, .blue = kFull}, .alpha = kFull};

void TestBackdrop() {
  const char *name = "boot picture";
  Picture picture;
  const Backdrop backdrop = PreparedBackdrop();
  DrawBackdrop(picture.canvas, backdrop);
  // The middle is at column 32 and row 21.6; the block around it.
  const double middle = picture.MeanRed(28, 18);
  Check(middle > 4.1 && middle < 4.3, name, "the gradient is #232323 behind the device, red's level 4.25 on the mean");
  const double corner = picture.MeanRed(kColumns - kBlock, kRows - kBlock);
  Check(corner > 2.0 && corner < 2.4, name, "and near #111111 at the farthest corner, red's level 2.07 there");
}

void TestPart() {
  const char *name = "boot picture";
  const Backdrop backdrop = PreparedBackdrop();
  const Box box{.left = 8, .top = 8, .width = kSide, .height = kSide};
  const auto white = PartOf(kWhite);
  Picture whole;
  DrawBackdrop(whole.canvas, backdrop);
  DrawPart(whole.canvas, {.box = box, .pixels = white, .under = UnderOf(backdrop, box)}, 1.0);
  Check(whole.At(8, 8) == 0xFFFF && whole.At(15, 15) == 0xFFFF, name, "a part all shown is its own color in its box");
  Picture gradient;
  DrawBackdrop(gradient.canvas, backdrop);
  Check(whole.At(7, 8) == gradient.At(7, 8) && whole.At(16, 15) == gradient.At(16, 15), name, "and leaves the gradient around it");
  Picture none;
  DrawBackdrop(none.canvas, backdrop);
  DrawPart(none.canvas, {.box = box, .pixels = white, .under = UnderOf(backdrop, box)}, 0.0);
  Check(none.pixels == gradient.pixels, name, "a part not shown draws the gradient alone");
  Picture half;
  DrawBackdrop(half.canvas, backdrop);
  DrawPart(half.canvas, {.box = box, .pixels = white, .under = UnderOf(backdrop, box)}, 0.5);
  const double halfway = half.MeanRed(8, 8);
  Check(halfway > 16.0 && halfway < 18.5, name, "half shown, white is halfway between the gradient and white");
  const auto clear = PartOf({});
  Picture transparent;
  DrawBackdrop(transparent.canvas, backdrop);
  DrawPart(transparent.canvas, {.box = box, .pixels = clear, .under = UnderOf(backdrop, box)}, 1.0);
  Check(transparent.pixels == gradient.pixels, name, "a part without opacity shows the gradient through");
}

void TestRedrawn() {
  const char *name = "boot picture";
  const Backdrop backdrop = PreparedBackdrop();
  const Box box{.left = 20, .top = 12, .width = kSide, .height = kSide};
  const auto gray = PartOf({.color = {.red = 0x4000, .green = 0x3000, .blue = 0x2000}, .alpha = 0x8000});
  Picture once;
  DrawBackdrop(once.canvas, backdrop);
  DrawPart(once.canvas, {.box = box, .pixels = gray, .under = UnderOf(backdrop, box)}, 0.8);
  Picture twice;
  DrawBackdrop(twice.canvas, backdrop);
  DrawPart(twice.canvas, {.box = box, .pixels = gray, .under = UnderOf(backdrop, box)}, 0.3);
  DrawPart(twice.canvas, {.box = box, .pixels = gray, .under = UnderOf(backdrop, box)}, 0.8);
  Check(once.pixels == twice.pixels, name, "a part drawn again over itself is the same as drawn once, so a fade leaves no seam");
}

void TestCut() {
  const char *name = "boot picture";
  const Backdrop backdrop = PreparedBackdrop();
  const auto white = PartOf(kWhite);
  Picture cut;
  DrawBackdrop(cut.canvas, backdrop);
  DrawPart(cut.canvas, {.box = {.left = kColumns - 4, .top = -4, .width = kSide, .height = kSide}, .pixels = white, .under = UnderOf(backdrop, {.left = kColumns - 4, .top = -4, .width = kSide, .height = kSide})}, 1.0);
  Check(cut.At(kColumns - 1, 0) == 0xFFFF && cut.At(kColumns - 4, 3) == 0xFFFF, name, "a part reaching past an edge is cut there");
  Picture gradient;
  DrawBackdrop(gradient.canvas, backdrop);
  Picture wrong;
  DrawBackdrop(wrong.canvas, backdrop);
  DrawPart(wrong.canvas, {.box = {.left = 8, .top = 8, .width = kSide, .height = kSide - 1}, .pixels = white, .under = UnderOf(backdrop, {.left = 8, .top = 8, .width = kSide, .height = kSide - 1})}, 1.0);
  Check(wrong.pixels == gradient.pixels, name, "a part whose pixels aren't its box's draws nothing");
}

}  // namespace

int main() {
  TestBackdrop();
  TestPart();
  TestRedrawn();
  TestCut();
  return prvsly::test::Finish();
}
