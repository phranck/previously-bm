/**
 * @file screen_calls_test.cpp
 * @brief Tests the source selected for the single emulated monitor.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/screen/next_screen.h"
#include "emulator/previous/screen/screen_copy.hpp"

#include "core/testing/check.hpp"

#include <configuration.h>
#include <screen.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

extern "C" std::uint8_t *NEXTVideo;

namespace {

using prvsly::test::Check;

constexpr const char *kName = "screen calls";
constexpr std::size_t kDimensionLine = 4608;
constexpr std::size_t kDimensionBytes = 0x400000;
constexpr std::size_t kCpuBytes = 0x200000;
constexpr std::size_t kStride = prvsly::kNextScreenWidth + 80;
constexpr std::uint16_t kMarker = 0x1234;

std::vector<std::uint8_t> s_Cpu(kCpuBytes, 0);
std::vector<std::uint8_t> s_Dimension2(kDimensionBytes, 0);
std::vector<std::uint8_t> s_Dimension4(kDimensionBytes, 0);
std::vector<std::uint16_t> s_Frame(kStride * prvsly::kNextScreenHeight, kMarker);
/// The frame buffer of the cube's own display, `kStride` pixels a line.
std::vector<std::uint16_t> s_CubeFrame(kStride * prvsly::kNextScreenHeight, kMarker);
bool s_CpuEnabled = true;
bool s_DimensionEnabled = true;
std::string s_StatusMessage;
std::uint32_t s_StatusMilliseconds = 0;

/** @brief Writes one BGRA pixel into a dimension source. */
void Pixel(std::vector<std::uint8_t> &source, std::size_t row, std::size_t pixel, std::uint8_t red, std::uint8_t green, std::uint8_t blue) {
  const std::size_t offset = (row * kDimensionLine) + (pixel * 4);
  source.at(offset) = blue;
  source.at(offset + 1) = green;
  source.at(offset + 2) = red;
  source.at(offset + 3) = 0;
}

/** @brief A frame-buffer pixel. */
std::uint16_t Shown(std::size_t row, std::size_t column) { return s_Frame.at((row * kStride) + column); }

/** @brief A pixel of the cube's own display's frame buffer. */
std::uint16_t CubeShown(std::size_t row, std::size_t column) { return s_CubeFrame.at((row * kStride) + column); }

/** @brief Resets the sources, settings and attached frame buffers. */
void Prepare() {
  ConfigureParams = CNF_PARAMS{};
  std::ranges::fill(s_Cpu, 0);
  std::ranges::fill(s_Dimension2, 0);
  std::ranges::fill(s_Dimension4, 0);
  std::ranges::fill(s_Frame, kMarker);
  std::ranges::fill(s_CubeFrame, kMarker);
  s_CpuEnabled = true;
  s_DimensionEnabled = true;
  s_StatusMessage.clear();
  s_StatusMilliseconds = 0;
  NEXTVideo = s_Cpu.data();
  Screen_Reset();
  prvsly_next_screen_attach(s_Frame.data(), static_cast<int>(kStride));
  prvsly_next_cube_screen_attach(s_CubeFrame.data(), static_cast<int>(kStride));
}

}  // namespace

extern "C" {

CNF_PARAMS ConfigureParams;
std::uint8_t *NEXTVideo = nullptr;

bool Video_Enabled(void) { return s_CpuEnabled; }

std::uint32_t *nd_vram_for_slot(int slot) {
  if (slot == 2) {
    return reinterpret_cast<std::uint32_t *>(s_Dimension2.data());
  }
  if (slot == 4) {
    return reinterpret_cast<std::uint32_t *>(s_Dimension4.data());
  }
  return nullptr;
}

bool nd_video_enabled(int slot) {
  static_cast<void>(slot);
  return s_DimensionEnabled;
}

void Statusbar_AddMessage(const char *msg, uint32_t msecs) {
  s_StatusMessage = msg == nullptr ? "" : msg;
  s_StatusMilliseconds = msecs;
}

}  // extern "C"

namespace {

/** @brief Checks the Previous-only calls and a frame buffer that cannot be attached. */
void TestPreviousCalls() {
  Prepare();
  Screen_EnterFullScreen();
  Screen_ReturnFromFullScreen();
  Screen_SetMouseGrab(false);
  Screen_ShowMainWindow();
  Screen_TitlebarChanged();
  Screen_StatusbarUpdate();
  Screen_StatusbarMessage("dimension", 125);
  Check(s_StatusMessage == "dimension" && s_StatusMilliseconds == 125 && bGrabMouse && bInFullScreen && NeXT_SCRN_W == 1120 && NeXT_SCRN_H == 832 &&
            screen_w == 1120 && screen_h == 832,
        kName, "Previous's calls preserve the single monitor and forward its status message");
  prvsly_next_screen_attach(nullptr, static_cast<int>(kStride));
  Check(prvsly_next_screen_copy(1) == 0, kName, "a missing frame buffer is not copied to");
  prvsly_next_screen_attach(s_Frame.data(), 4);
  Check(prvsly_next_screen_copy(1) == 0, kName, "a frame buffer with a narrow pitch is not copied to");
}

/** @brief Checks the CPU's color source, disabled video and explicit row redraws. */
void TestCpuSourceAndRedraw() {
  Prepare();
  ConfigureParams.Screen.nSingleModeSlot = 0;
  ConfigureParams.System.bColor = true;
  ConfigureParams.System.bTurbo = false;
  s_Cpu.at(0) = 0xF0;
  s_Cpu.at(1) = 0;
  Check(prvsly_next_screen_copy(0) == 1 && Shown(0, 0) == 0xF800, kName, "slot 0 reads the CPU's big-endian color pixels");

  s_Frame.at(0) = kMarker;
  s_Frame.at(kStride) = kMarker;
  prvsly_next_screen_redraw_rows(0, 1);
  Check(prvsly_next_screen_copy(0) == 1 && Shown(0, 0) == 0xF800 && Shown(1, 0) == kMarker,
        kName, "an explicit redraw restores only the requested row");
  s_Frame.at(0) = kMarker;
  prvsly_next_screen_redraw_rows(-1, -1);
  Check(prvsly_next_screen_copy(0) == 0 && Shown(0, 0) == kMarker, kName, "negative redraw bounds request no rows");
  s_CpuEnabled = false;
  Check(prvsly_next_screen_copy(0) == 1 && Shown(0, 0) == 0, kName, "disabled CPU video blanks the monitor");
}

void TestSlotSelectionAndChanges() {
  Prepare();
  Pixel(s_Dimension2, 0, 0, 255, 0, 0);
  Pixel(s_Dimension2, 1, 0, 255, 255, 255);
  Pixel(s_Dimension4, 0, 0, 0, 0, 255);
  ConfigureParams.Dimension.nConsoleSlot = 2;
  ConfigureParams.Screen.nSingleModeSlot = 0;
  Check(prvsly_next_screen_copy(0) == 1 && Shown(0, 0) == 0xFFFF, kName,
        "the console slot alone does not replace the CPU monitor when single mode selects slot 0");

  ConfigureParams.Screen.nSingleModeSlot = 2;
  ConfigureParams.System.bColor = false;
  ConfigureParams.System.bTurbo = true;
  Check(prvsly_next_screen_copy(0) == 1 && Shown(0, 0) == 0xF800 && Shown(1, 0) == 0xFFFF,
        kName, "slot 2 selects BGRA dimension pixels and the 4608-byte stride independently of Turbo and bColor");
  Check(Shown(0, prvsly::kNextScreenWidth) == kMarker, kName, "only visible dimension pixels are copied");

  ConfigureParams.Screen.nSingleModeSlot = 0;
  Check(prvsly_next_screen_copy(0) == 1 && Shown(0, 0) == 0xFFFF, kName, "returning to slot 0 restores the CPU picture");
  ConfigureParams.Screen.nSingleModeSlot = 2;
  Check(prvsly_next_screen_copy(0) == 1 && Shown(0, 0) == 0xF800, kName, "returning to slot 2 restores its picture too");
  ConfigureParams.Screen.nSingleModeSlot = 4;
  Check(prvsly_next_screen_copy(0) == 1 && Shown(0, 0) == 0x001F, kName, "another dimension slot is not served from the previous slot's cache");
  s_DimensionEnabled = false;
  Check(prvsly_next_screen_copy(0) == 1 && Shown(0, 0) == 0, kName, "disabled dimension video blanks the selected monitor");
  Check(prvsly_next_screen_copy(0) == 0, kName, "an already blank disabled monitor copies nothing more");
  s_DimensionEnabled = true;
  ConfigureParams.Screen.nSingleModeSlot = 6;
  Check(prvsly_next_screen_copy(0) == 1 && Shown(0, 0) == 0, kName, "a slot with no board blanks rather than keeping the previous monitor");
}

/** @brief Checks the cube's own display beside a NeXTdimension's picture. */
void TestCubeScreenBesideDimension() {
  Prepare();
  ConfigureParams.Dimension.nConsoleSlot = 2;
  ConfigureParams.Screen.nSingleModeSlot = 2;
  ConfigureParams.System.bColor = true;
  Pixel(s_Dimension2, 0, 0, 255, 0, 0);
  s_Cpu.at(0) = 0x00;
  s_Cpu.at(1) = 0xF0;
  Check(prvsly_next_screen_copy(0) == 1 && Shown(0, 0) == 0xF800, kName, "the console picture shows the NeXTdimension's pixels");
  Check(prvsly_next_cube_screen_copy(0) == 1 && CubeShown(0, 0) == 0x001F, kName,
        "the cube's own display is copied beside a NeXTdimension's picture");
  Check(CubeShown(0, prvsly::kNextScreenWidth) == kMarker, kName, "only the cube display's visible pixels are copied");

  s_Cpu.at(2) = 0xF0;
  Check(prvsly_next_screen_copy(0) == 0, kName, "a change of the cube's display leaves the console picture alone");
  Check(prvsly_next_cube_screen_copy(0) == 1 && CubeShown(0, 1) == 0xF800, kName, "the changed line is copied to the cube's picture");
  Check(prvsly_next_cube_screen_copy(0) == 0, kName, "an unchanged cube display copies nothing more");

  s_CubeFrame.at(0) = kMarker;
  Screen_Reset();
  Check(prvsly_next_cube_screen_copy(0) == 1 && CubeShown(0, 0) == 0x001F, kName, "a reset copies the cube's display whole again");
  s_CubeFrame.at(0) = kMarker;
  Check(prvsly_next_cube_screen_copy(1) == 1 && CubeShown(0, 0) == 0x001F, kName, "a forced copy copies the cube's display whole");
}

/** @brief Checks that the cube's own picture is black while the cube's display is the console. */
void TestCubeScreenWithoutDimension() {
  Prepare();
  ConfigureParams.Screen.nSingleModeSlot = 2;
  ConfigureParams.System.bColor = true;
  s_Cpu.at(0) = 0xF0;
  Check(prvsly_next_cube_screen_copy(0) == 1 && CubeShown(0, 0) == 0xF800, kName, "the cube's display is copied while slot 2 is shown");
  ConfigureParams.Screen.nSingleModeSlot = 0;
  Check(prvsly_next_screen_copy(0) == 1 && Shown(0, 0) == 0xF800, kName, "the console picture is the cube's display");
  Check(prvsly_next_cube_screen_copy(0) == 1 && CubeShown(0, 0) == 0, kName,
        "the second picture is blanked once the cube's display is the console");
  Check(prvsly_next_cube_screen_copy(0) == 0, kName, "the blank second picture copies nothing more");
  prvsly_next_cube_screen_attach(nullptr, static_cast<int>(kStride));
  Check(prvsly_next_cube_screen_copy(1) == 0, kName, "without its frame buffer the cube's picture is not copied to");
}

}  // namespace

int main() {
  TestPreviousCalls();
  TestCpuSourceAndRedraw();
  TestSlotSelectionAndChanges();
  TestCubeScreenBesideDimension();
  TestCubeScreenWithoutDimension();
  return prvsly::test::Finish();
}
