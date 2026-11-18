//
// boot_layout_test.cpp
//
// Tests where the boot screen's parts stand (core/boot/boot_layout.hpp): the
// cube for the NeXT Computer and the NeXTcube and the station for the
// NeXTstation; the cube 496 by 512 and the station 640 wide on 1536 rows, and
// the cube 360 high on 1080 and 200 on 600; the device centered across with
// its middle at 45 % of the rows; the wordmark centered under it at the
// whole multiple of 540 rows; and the gradient from #232323 behind the
// device to #111111 at its reach, scaled with the rows, blended in linear
// light.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/boot/boot_layout.hpp"
#include "core/testing/check.hpp"

#include <cmath>

namespace {

using prvsly::boot::Backdrop;
using prvsly::boot::Device;
using prvsly::boot::DeviceOf;
using prvsly::boot::Layout;
using prvsly::boot::LayOut;
using prvsly::boot::Size;
using prvsly::test::Check;
namespace next = prvsly::next;

/// The cube's photo, 888 by 917, and the station's, 1631 by 333.
constexpr Size kCubePhoto{.width = 888, .height = 917};
constexpr Size kStationPhoto{.width = 1631, .height = 333};
/// The wordmark at its own pixels, 177 by 18.
constexpr Size kWordmark{.width = 177, .height = 18};
/// next5's screen, 2048 by 1536, and next4's, 1024 by 600.
constexpr Size kNext5{.width = 2048, .height = 1536};
constexpr Size kNext4{.width = 1024, .height = 600};

void TestDevice() {
  const char *name = "boot layout";
  Check(DeviceOf(next::Model::Cube030) == Device::Cube && DeviceOf(next::Model::Cube040) == Device::Cube, name,
        "the NeXT Computer and the NeXTcube show the cube");
  Check(DeviceOf(next::Model::Station) == Device::Station, name, "every NeXTstation shows the station");
}

void TestSizes() {
  const char *name = "boot layout";
  const Layout cube = LayOut(kNext5, Device::Cube, kCubePhoto, kWordmark);
  Check(cube.device.width == 496 && cube.device.height == 512, name, "the cube is 496 by 512 on 1536 rows, fitted into 512 by 512");
  const Layout station = LayOut(kNext5, Device::Station, kStationPhoto, kWordmark);
  Check(station.device.width == 640 && station.device.height == 131, name, "the station is 640 wide on 1536 rows");
  Check(LayOut({.width = 1920, .height = 1080}, Device::Cube, kCubePhoto, kWordmark).device.height == 360 &&
            LayOut(kNext4, Device::Cube, kCubePhoto, kWordmark).device.height == 200,
        name, "the cube is 360 high on 1080 rows and 200 on 600");
}

void TestPlaces() {
  const char *name = "boot layout";
  const Layout cube = LayOut(kNext5, Device::Cube, kCubePhoto, kWordmark);
  Check(cube.device.left == 776 && cube.device.top == 435, name, "the cube centered across, its middle at 45 % of the rows");
  Check(cube.wordmark_scale == 2 && cube.wordmark.width == 354 && cube.wordmark.height == 36 && cube.wordmark.left == 847, name,
        "the wordmark doubled on 1536 rows and centered across");
  Check(cube.wordmark.top == 435 + 512 + 56, name, "under the device by its gap, doubled too");
  const Layout small = LayOut(kNext4, Device::Cube, kCubePhoto, kWordmark);
  Check(small.wordmark_scale == 1 && small.wordmark.width == 177 && small.wordmark.top == small.device.top + 200 + 28, name,
        "and at its own pixels on 600 rows");
  Check(LayOut(kNext5, Device::Cube, kCubePhoto, {}).wordmark.width == 0, name, "no wordmark lays out none");
  Check(LayOut({}, Device::Cube, kCubePhoto, kWordmark).device.width == 0 && LayOut(kNext5, Device::Cube, {}, kWordmark).device.width == 0,
        name, "no screen or no photo lays out nothing");
}

void TestBackdrop() {
  const char *name = "boot layout";
  const Layout cube = LayOut(kNext5, Device::Cube, kCubePhoto, kWordmark);
  Check(cube.middle_column == 1024.0 && std::fabs(cube.middle_row - 691.2) < 1e-9, name, "the gradient's middle is the device's");
  Check(std::fabs(cube.reach - 1132.0) < 1e-9 && std::fabs(LayOut(kNext4, Device::Cube, kCubePhoto, kWordmark).reach - 442.1875) < 1e-9,
        name, "and it reaches #111111 1132 pixels out on 1536 rows, scaled with the rows");
  Backdrop backdrop;
  Check(backdrop.Prepare(cube), name, "the gradient is prepared");
  const auto middle = backdrop.At({.column = 1023, .row = 690});
  Check(middle.red >= 0x22F0 && middle.red <= 0x2300 && middle.green == middle.red && middle.blue == middle.red, name,
        "#232323 behind the device's middle");
  Check(backdrop.At({.column = 0, .row = 1535}).red == 0x1100 && backdrop.At({.column = 1024 + 1132, .row = 691}).red == 0x1100, name,
        "#111111 from the reach out, the corners among it");
  // Halfway out, light halfway between #232323's and #111111's is 27.4 of
  // 255 in sRGB, where a straight blend of the values would be 26.
  const auto halfway = backdrop.At({.column = 1024 + 566, .row = 691});
  Check(halfway.red > 0x1B40 && halfway.red < 0x1B80, name, "and between them blended in linear light, as the mockups are");
  Backdrop flat;
  Check(flat.Prepare(Layout{}) && flat.At({.column = 0, .row = 0}).red == 0x1100 && flat.At({.column = 500, .row = 300}).red == 0x1100, name,
        "a gradient without a reach is #111111 everywhere");
  Check(Backdrop{}.At({.column = 5, .row = 5}).red == 0, name, "and one not prepared is black");
}

}  // namespace

int main() {
  TestDevice();
  TestSizes();
  TestPlaces();
  TestBackdrop();
  return prvsly::test::Finish();
}
