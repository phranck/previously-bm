/**
 * @file screen_capture.hpp
 * @brief A copy of what a display shows, taken between two of the emulator's frames, as a binary PPM.
 *
 * The board tells the capture where the emulator's frame buffer is, which part
 * of it is shown and which picture is shown in its place
 * (`HostAv::VideoInit()`, `SetView()` and `SetReplacement()` in
 * `boards/raspberry-pi/kernel/host_av.hpp`), and lets it copy before every
 * frame it shows (`HostAv::Present()`). Whoever wants a picture asks with
 * `ScreenCapture::Take()`, which waits for that copy: the admin's
 * `GET /api/screen` and the test build's `GET /api/test/screen`
 * (`interface/test-api/testapi.hpp`). Both read the same bytes, made by
 * `prvsly_screenshot_ppm()` (`screenshot.h`).
 *
 * The board and the readers may run on different cores. Only the emulator's
 * thread touches the frame buffer, the part shown and the picture in its
 * place, and sizes and fills the copy. A reader hands the copy's buffer to it
 * through one queue and gets it back filled through another
 * (`input::SpscQueue` in `core/concurrency/spsc_queue.hpp`), so the buffer
 * belongs to one side at a time. The readers are tasks on one core that take
 * turns: one that asks while another still waits shares that one's copy, and
 * the next picture taken once both have it writes over it, so a reader uses
 * or copies its picture before it lets another task run.
 *
 * Pure apart from the wait, which the caller hands in, so
 * `screen_capture_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_SCREENSHOT_SCREEN_CAPTURE_HPP_
#define PRVSLY_CORE_SCREENSHOT_SCREEN_CAPTURE_HPP_

#include "core/concurrency/spsc_queue.hpp"
#include "core/memory/heap_array.hpp"
#include "core/picture/replacement.h"
#include "core/screenshot/screenshot.h"

#include <atomic>
#include <cstdint>
#include <span>

namespace prvsly {

/// How long `ScreenCapture::Take()` waits for the emulator to copy a frame: `2000` ms. The emulator copies one at every frame it shows, also while its menu or a message is shown, so without one by then it is not showing any.
inline constexpr unsigned kCaptureWaitMs = 2000;

/// How often `ScreenCapture::Take()` looks whether the frame is copied: every `10` ms, the caller's wait letting the emulator run in between.
inline constexpr unsigned kCapturePollMs = 10;

/** @brief The emulator's frame buffer, as the board allocated it. */
struct CaptureFrameBuffer {
  /// Its RGB565 pixels, as `core/picture/rgb565.h` lays them out; `nullptr`, the default, before there is one.
  const std::uint16_t *pixels = nullptr;
  /// Its bytes a row, two a pixel: on the Pi the NeXT screen's `1120` pixels make `2240`; `0` by default.
  int pitch_bytes = 0;
  /// Its rows: on the Pi the NeXT screen's `832`; `0` by default. A part shown that reaches past them is not copied.
  int rows = 0;
};

/** @brief The part of the frame buffer that is shown. */
struct CaptureArea {
  int left = 0;    ///< Its left column, from `0`; `0` by default.
  int top = 0;     ///< Its top row, from `0`; `0` by default.
  int width = 0;   ///< Its columns, from `1` to `PRVSLY_PPM_SIDE_MAX`; `0`, no part, by default.
  int height = 0;  ///< Its rows, likewise; `0` by default.
};

/** @brief What came of asking for a picture. */
enum class CaptureResult : std::uint8_t {
  kTaken,         ///< The picture is there: `Capture::ppm` holds it.
  kNoFrameBuffer, ///< The board has given no frame buffer yet; the default.
  kNoSize,        ///< What is shown has a side outside `1` to `PRVSLY_PPM_SIDE_MAX`.
  kNoFrame,       ///< No frame was copied within `kCaptureWaitMs`, or what is shown has a negative edge or reaches past the frame buffer's rows.
  kNoMemory,      ///< The buffer for the picture could not be allocated.
};

/** @brief A picture of what the display shows, or why there is none. */
struct Capture {
  CaptureResult result = CaptureResult::kNoFrameBuffer;  ///< Whether it was taken; `kNoFrameBuffer` by default.
  /// The binary PPM, `"P6"`, its width and height and `255`, then three bytes a pixel, row by row from the top left; valid until the next `ScreenCapture::Take()`. Empty unless `result` is `kTaken`, and by default.
  std::span<const unsigned char> ppm{};
  int width = 0;   ///< The picture's columns; `0` unless it was taken, and by default.
  int height = 0;  ///< Its rows; `0` unless it was taken, and by default.

  /**
   * @brief The picture's pixels without the PPM's header.
   * @return Three bytes a pixel, red, green and blue from `0` to `255`, `width` times `height` of them; empty unless it was taken.
   */
  [[nodiscard]] std::span<const unsigned char> Pixels() const;
};

/**
 * @brief How the caller of `ScreenCapture::Take()` waits while the emulator runs.
 * @param milliseconds How long, `kCapturePollMs`.
 */
using CaptureWait = void (*)(unsigned milliseconds);

/** @brief The copies of what the display shows. */
class ScreenCapture {
public:
  /**
   * @brief Takes the emulator's frame buffer, once the board has allocated it: the emulator's thread.
   * @param frame The buffer, its bytes a row and its rows.
   */
  void SetFrameBuffer(const CaptureFrameBuffer &frame);

  /**
   * @brief Takes the part of the frame buffer that is shown, each time the emulator lays out its picture: the emulator's thread.
   * @param area The part: the NeXT's whole screen, `0`, `0`, `1120` by `832`, or the menu's area, `0`, `0`, `640` by `460`.
   */
  void SetView(const CaptureArea &area);

  /**
   * @brief Takes the picture shown in place of the emulator's, each time the emulator shows one, changes it or shows its own again: the emulator's thread.
   * @param replacement The picture, whose pixels are read where they are at each copy; one without pixels, or with a side outside `1` to `PRVSLY_REPLACEMENT_SIDE_MAX`, is none.
   */
  void SetReplacement(const prvsly_replacement &replacement);

  /**
   * @brief Copies what is shown into the buffer a reader handed over, if one waits, and hands it back; the board calls it before every frame it shows, on the emulator's thread.
   *
   * Without a frame buffer, or with nobody asking, it does nothing.
   */
  void Present();

  /**
   * @brief Asks for a picture and waits for the next frame's copy, or for the copy another call that waits already asked for: the readers' core.
   * @param wait How to wait `kCapturePollMs` at a time while the emulator runs; it is called until the copy is there or `kCaptureWaitMs` have passed.
   * @return The picture, or why there is none. Its bytes stay until the next copy, which the next call once every waiting call has returned writes over them.
   */
  [[nodiscard]] Capture Take(CaptureWait wait);

private:
  /** @brief The copy's buffer and what the emulator made of it, which belongs to the readers or to the emulator in turn. */
  struct Shot {
    /// The PPM; empty at the start. The emulator grows it to the largest picture asked for, `2795552` bytes for the NeXT's whole screen, and keeps it unless growing fails.
    HeapArray<unsigned char> ppm{};
    /// What came of the copy: `kTaken`, `kNoSize`, `kNoFrame` or `kNoMemory`; `kNoFrame` at the start.
    CaptureResult result = CaptureResult::kNoFrame;
    unsigned length = 0;  ///< The PPM's bytes as copied; `0` at the start, and `0` for a part the copy refused.
    int width = 0;        ///< The copied picture's columns; `0` at the start.
    int height = 0;       ///< Its rows; `0` at the start.
  };

  /// The places of each queue: `2`, so it holds the one buffer there is.
  static constexpr std::size_t kQueuePlaces = 2;

  /**
   * @brief Takes the buffer back where the emulator has filled it: the readers' core.
   * @return `true` once the copy is the readers', filled since it was asked for; `false` while it is still the emulator's or was never handed over.
   */
  bool Collected();

  // The emulator's thread alone.
  prvsly_screen m_Screen{};             ///< The frame buffer and the part shown; all `0` at the start.
  prvsly_replacement m_Replacement{};   ///< The picture in place of the emulator's; none, all `0`, at the start.

  // Between the two.
  /// Whether the board has given a frame buffer, stored with release by `SetFrameBuffer()`; `false` at the start.
  std::atomic<bool> m_bFrameBuffer{false};
  input::SpscQueue<Shot *, kQueuePlaces> m_Asked{};   ///< The buffer handed to the emulator to fill; empty at the start.
  input::SpscQueue<Shot *, kQueuePlaces> m_Filled{};  ///< The buffer the emulator filled and handed back; empty at the start.

  // The readers' core alone, but for `m_Shot` while it is the emulator's.
  Shot m_Shot{};                ///< The one buffer; the readers' at the start.
  bool m_bOut = false;          ///< Whether `m_Shot` is the emulator's, handed over and not yet taken back; `false` at the start.
  bool m_bReady = false;        ///< Whether `m_Shot` was filled since it was asked for and is the readers' again; `false` at the start.
  unsigned m_nReaders = 0;      ///< How many `Take()` calls wait now, from tasks that take turns; `0` at the start. The first asks for a copy, and the last lets go of it.
};

/**
 * @brief The one capture of this machine's display.
 * @return It, made at the first call; the board, the admin and the test build all use this one.
 */
ScreenCapture &TheScreenCapture();

/**
 * @brief The one capture of the cube's own display beside a NeXTdimension's picture.
 * @return It, made at the first call. The board gives it the buffer the emulator copies the cube's display into once it opens one (`prvsly_picture_open_second()` in `host/picture.h`), and until then a picture asked of it is refused with `CaptureResult::kNoFrameBuffer`. The test build's `GET /api/test/screen?slot=0` reads it.
 */
ScreenCapture &TheCubeCapture();

}  // namespace prvsly

#endif  // PRVSLY_CORE_SCREENSHOT_SCREEN_CAPTURE_HPP_
