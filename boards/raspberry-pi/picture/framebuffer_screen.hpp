/**
 * @file framebuffer_screen.hpp
 * @brief The picture in the firmware's framebuffer.
 *
 * Circle's framebuffer driver (`CBcmFrameBuffer`) asks the VideoCore
 * firmware for a framebuffer through the mailbox property interface, and
 * the firmware puts it on the screen. The framebuffer is the size of the
 * display, RGB565 like the emulator's picture, or 32-bit where the
 * firmware keeps another depth (the Pi 5). The sharp picture is copied into
 * it. Two pages are drawn in turn, flipped with the virtual offset and
 * paced by the vertical blank. `Pi4Video` keeps one as the picture's way to
 * the screen with `video_driver=firmware` and as the fall back of the
 * others, and the Pi 5's direct driver takes its buffers from its memory.
 *
 * Sources:
 *  - Circle, `include/circle/bcmframebuffer.h` and `lib/bcmframebuffer.cpp`:
 *    the framebuffer class, page flipping with `SetVirtualOffset()` and
 *    `WaitForVerticalSync()`, 32-bit pixels being ARGB8888, and asking for
 *    the display's size (`PROPTAG_GET_DISPLAY_DIMENSIONS`,
 *    `include/circle/bcmpropertytags.h`), with the same sanity limits.
 *  - Raspberry Pi firmware wiki, "Mailbox property interface"
 *    (https://github.com/raspberrypi/firmware/wiki/Mailbox-property-interface):
 *    the property tags those methods send.
 *  - Circle, `lib/sched/scheduler.cpp`: `CScheduler::Yield()` runs Circle's
 *    tasks on the core that calls it (core 1 here), which is how they run
 *    while `WaitForVerticalSync()` waits for a frame.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_PICTURE_FRAMEBUFFER_SCREEN_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_PICTURE_FRAMEBUFFER_SCREEN_HPP_

#include "core/picture/source_picture.hpp"
#include "core/picture/view_layout.hpp"
#include "core/hdmi/video_modes.hpp"
#include "core/memory/heap_array.hpp"

#include <circle/bcmframebuffer.h>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

namespace av {

/**
 * @brief The display's size, as `CBcmFrameBuffer` finds it when given 0 x 0.
 *
 * `Pi4Video::Initialize()` asks it once, for the framebuffer's size and for
 * `prvsly_display_size()` without the HVS.
 *
 * @return The size the firmware reports, within 640x480 to 4096x2160
 *         (`kDisplayMin` and `kDisplayMax` in `framebuffer_screen.cpp`), or
 *         640x480 if it reports none or another.
 */
kms::Size QueryDisplaySize();

/** @brief The firmware's framebuffer, double buffered. */
class FramebufferScreen {
public:
  /// RGB565, what the emulator draws: `16` bits a pixel, asked for first, so
  /// lines are copied as they are.
  static constexpr unsigned kRgb565Depth = 16;
  /// `0xAARRGGBB`, the firmware's fall back and the Pi 5's depth: `32` bits
  /// a pixel, asked for when 16 is refused. Each pixel is converted from
  /// RGB565 and opaque, and black is opaque black.
  static constexpr unsigned kArgbDepth = 32;

  /**
   * @brief Takes a framebuffer the display's size from the firmware, logs
   *        its size, depth, pages, pitch and address, paints it black and
   *        shows the first page.
   * @param display The display's size, from `QueryDisplaySize()`.
   * @return `false` if the framebuffer object cannot be allocated or the
   *         firmware gives none, which is logged as `"Cannot allocate a
   *         framebuffer"`.
   */
  bool Initialize(const kms::Size &display);

  /**
   * @brief The framebuffer's bits a pixel.
   * @return `8`, `16` or `32` once taken, `0` before; nothing is drawn into
   *         an 8-bit one.
   */
  [[nodiscard]] unsigned Depth() const { return m_nDepth; }

  /**
   * @brief The framebuffer's size.
   * @return Its pixels, as the firmware gave them; `0` by `0` before.
   */
  [[nodiscard]] kms::Size Size() const { return m_Size; }

  /**
   * @brief Both pages, for the direct driver's buffers on the Pi 5.
   * @return The framebuffer's memory as 32-bit words: its pages times its
   *         height times its pitch, in bytes.
   */
  [[nodiscard]] std::span<std::uint32_t> Memory() const;

  /**
   * @brief The framebuffer's pitch.
   * @return Bytes from one line to the next, as the firmware gave them; `0`
   *         before.
   */
  [[nodiscard]] unsigned Pitch() const { return m_nPitch; }

  /**
   * @brief Paints both pages black: `0` at 16 bits, opaque black at 32
   *        (`kOpaqueBlackPair`). `Pi4Video::Blank()` shows black this way
   *        without the HVS.
   */
  void Clear();

  /**
   * @brief Places the view and clears the pages for it.
   *
   * The picture is the largest whole multiple of the view's height the
   * framebuffer takes, its width and left edge aligned for the stores
   * (`FramebufferAlignment()`).
   *
   * @param request The view's height, aspect and scale.
   * @param view The part of the emulator's picture shown, for the
   *        picture's columns.
   * @return Where the picture goes, or all `0` if a line or column buffer
   *         cannot be allocated. `DrawSharp()` draws nothing then.
   */
  Placement Place(const ViewRequest &request, const ViewRect &view);

  /**
   * @brief Where the picture goes.
   * @return The last `Place()`'s answer; all `0` before.
   */
  [[nodiscard]] const Placement &Where() const { return m_Placement; }

  /**
   * @brief Draws the sharp picture into the page drawn next, on the picture's worker.
   *
   * Each line of the picture's place shows the view's line it falls on:
   * at a whole multiple every emulated line as often, shrunk some of them
   * not at all.
   *
   * @param source The emulator's picture.
   */
  void DrawSharp(const SourcePicture &source);

  /**
   * @brief Shows the page just drawn.
   *
   * With two pages it moves the virtual offset to it; with one the frame was
   * drawn where it is shown. Either way the other page is drawn next.
   *
   * @param wait_vsync `true` to wait for the vertical blank: after it the
   *        other page is off the screen and free to draw the next frame
   *        into. `false` returns at once.
   */
  void Flip(bool wait_vsync);

private:
  /**
   * @brief Asks the firmware for a framebuffer at the first depth it gives.
   *
   * The depth and pages taken are the ones the firmware actually gave, from
   * its pitch and size: the Pi 5's firmware keeps the depth `config.txt`
   * sets, and may leave out the second page.
   *
   * @param size The size asked for.
   * @param depths The depths tried, in turn: `kSharpDepths`, `16` then `32`.
   * @return `false` if the framebuffer object cannot be allocated or the
   *         firmware gives none of 8, 16 or 32 bits.
   */
  bool Take(const kms::Size &size, std::span<const unsigned> depths);

  /**
   * @brief One page.
   * @param page `0` or `1`; with one page, the one.
   * @return Its bytes, its height times the pitch.
   */
  [[nodiscard]] std::span<std::byte> Page(unsigned page) const;

  /**
   * @brief One line of the page drawn next, from the picture's left edge.
   * @param line The page's line, from `0` up to its height less one.
   * @return Its bytes from `Where().left` to the line's end.
   */
  [[nodiscard]] std::span<std::byte> BackLine(unsigned line) const;

  /**
   * @brief Waits for the vertical blank, letting Circle's tasks run until
   *        3 ms before it is due (`kVsyncMarginTicks`), and learns the
   *        frame's period from the waits.
   */
  void WaitForVerticalSync();

  /// Circle's framebuffer, once `Take()` got one; none at the start.
  std::unique_ptr<CBcmFrameBuffer> m_FrameBuffer;
  /// Bits a pixel: `8`, `16` or `32`; `0` at the start.
  unsigned m_nDepth = 0;
  kms::Size m_Size;                                ///< Its pixels; none at the start.
  unsigned m_nPitch = 0;                           ///< Bytes a line; `0` at first.
  /// `2`, the start, or `1` if the firmware gave room for one only, and the
  /// frame is then drawn where it is shown.
  unsigned m_nPages = 2;
  /// The page drawn next, `0` or `1`; `1` at the start and after
  /// `Initialize()`, as page `0` is shown.
  unsigned m_nBackPage = 1;
  Placement m_Placement;                           ///< Where the picture goes; none at first.
  /// The view's column of each column drawn, the picture's width of them;
  /// none until `Place()`, and `DrawSharp()` draws nothing then.
  prvsly::HeapArray<std::uint16_t> m_Columns;
  /// One line drawn, at 16 bits; none until `Place()`.
  prvsly::HeapArray<std::uint16_t> m_SharpLine16;
  /// One line drawn, at 32 bits; none until `Place()`.
  prvsly::HeapArray<std::uint32_t> m_SharpLine32;
  /// When the last wait for vsync ended, in clock ticks of a microsecond;
  /// `0`, none yet, at the start.
  std::uint64_t m_nLastVsync = 0;
  /// The shortest time seen between two, in ticks; `0` while unknown, and
  /// the whole wait is then spent in the firmware's mailbox call.
  std::uint64_t m_nVsyncPeriod = 0;
};

}  // namespace av

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_PICTURE_FRAMEBUFFER_SCREEN_HPP_
