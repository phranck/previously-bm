/**
 * @file frames.hpp
 * @brief The double buffering both boards' direct display drivers share.
 *
 * Two 32-bit pixel buffers, shown in turn as one HVS plane: the kernel draws
 * a frame into the buffer not on screen, then flips, paced by the HVS
 * channel's frame counter. A board's `Display` brings the buffers' memory,
 * the plane's address as its HVS reads it, and whether its HVS can show a
 * plane (`display_core.hpp`).
 *
 * The picture's worker shows each frame and returns; a caller that waits
 * for the frame's refresh waits for it itself (`WaitForRefresh()`). Neither
 * wait enters Circle's scheduler, which core 0 owns. Each flip is counted by
 * the refreshes since the flip before (`prvsly::FlipPace`), which the front
 * end logs.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_FRAMES_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_FRAMES_HPP_

#include "boards/raspberry-pi/display/clock.hpp"
#include "boards/raspberry-pi/display/dma.hpp"
#include "boards/raspberry-pi/display/hvs_fields.hpp"
#include "boards/raspberry-pi/display/log_source.hpp"
#include "core/picture/flip_pace.hpp"
#include "core/picture/picture.hpp"
#include "core/picture/refresh_wait.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "core/numbers/rounding.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace kms {

/**
 * @brief Two pixel buffers shown in turn as one HVS plane.
 * @tparam Hvs The board's HVS: `FrameCount()`, `WaitForChange()`, `Show()`
 *         and `ShowBackground()`.
 * @tparam Plane The board's plane (`display_list.hpp`'s `PlaneOf`).
 */
template <typename Hvs, typename Plane>
class Frames {
public:
  /// The buffers: `2`, one drawn while the other is shown. Each board's
  /// `Allocate()` gives this many.
  static constexpr unsigned kBuffers = 2;
  /// The bytes of a pixel: `4`, `0xAARRGGBB`.
  static constexpr std::size_t kPixelBytes = sizeof(std::uint32_t);
  /// The buffers' pixels.
  using Buffers = std::array<std::span<std::uint32_t>, kBuffers>;
  /// The plane's address as the board's HVS reads it.
  using Address = decltype(Plane::address);

  /**
   * @brief Double buffering on an HVS.
   * @param hvs The board's HVS, which outlives this.
   */
  explicit Frames(Hvs &hvs) : m_pHvs(&hvs) {}

  /**
   * @brief Shows each frame as a layout says, and logs `"Picture "` with the
   *        source's size, where it is shown, at what size, and `"sharp"` or
   *        `"smooth"`.
   *
   * Each line of the buffers starts on 64 bytes, 16 pixels
   * (`kLinePixels`). New buffers are allocated only when the picture needs
   * more pixels than the ones it has.
   *
   * @param layout The source's size and where and how it is shown.
   * @param allocate Called as `allocate(words)` to free the buffers it gave
   *        before and give two of that many pixels, or none if there isn't
   *        the memory.
   * @param fits Called as `fits(plane)`: whether the HVS can show the plane.
   * @return `false` for a source with a side of `0`, if out of memory or if
   *         the HVS can't show it so, and no frame is shown then; `true`
   *         otherwise.
   */
  template <typename Allocate, typename Fits>
  bool SetPicture(const PictureLayout &layout, Allocate allocate, Fits fits) {
    if (layout.source.width == 0 || layout.source.height == 0) {
      return false;
    }
    const unsigned pitch = prvsly::RoundUpToMultiple(layout.source.width, kLinePixels);
    const std::size_t words = std::size_t{pitch} * layout.source.height;
    if (words > m_nBufferWords && !Reallocate(words, allocate)) {
      return false;
    }
    m_nPitch = pitch;
    m_Plane.pitch = static_cast<unsigned>(pitch * kPixelBytes);
    m_Plane.src_width = layout.source.width;
    m_Plane.src_height = layout.source.height;
    m_Plane.left = layout.left;
    m_Plane.top = layout.top;
    m_Plane.width = layout.shown.width;
    m_Plane.height = layout.shown.height;
    m_Plane.nearest = layout.nearest;
    m_bHavePicture = fits(m_Plane);
    prvsly::LogLine(kLogSource, LogNotice)
        << "Picture " << layout.source.width << 'x' << layout.source.height << " shown at " << layout.left
        << ',' << layout.top << ' ' << layout.shown.width << 'x' << layout.shown.height << ", "
        << (layout.nearest ? "sharp" : "smooth");
    return m_bHavePicture;
  }

  /**
   * @brief The buffer to draw the next frame into.
   *
   * Waits until it is off the screen, up to 100 ms (`kFrameTimeout`),
   * holding the core. The first wait that times out logs
   * `"The HVS has stopped (display off?)"`; the frame is drawn anyway.
   *
   * @return Its pixels and pitch; no pixels if there is no picture.
   */
  FrameTarget Begin() {
    if (!m_bHavePicture) {
      return {};
    }
    // The back buffer was on screen until the frame after the last flip.
    if (m_bFlipPending) {
      if (!BackBufferFree() && !WaitForFlip(m_nFlipCount) && !m_bTimedOut) {
        m_bTimedOut = true;
        prvsly::LogLine(kLogSource, LogWarning) << "The HVS has stopped (display off?)";
      }
      m_bFlipPending = false;
    }
    return {.pixels = Back(), .pitch = m_nPitch};
  }

  /**
   * @brief Whether `Begin()` would give the back buffer without waiting.
   *
   * The back buffer is on screen from the last flip until the HVS channel's
   * frame count moves on, and `Begin()` waits for that. The front end asks
   * first and shows a frame at a later turn instead
   * (`av::KmsScreen::CanPresent()`), so the emulator's core never spends the
   * rest of a refresh in the wait.
   *
   * @return `true` without a picture, without a flip since the last
   *         `Begin()`, and once the count has moved on from the flip's;
   *         `false` while the HVS still shows the back buffer.
   */
  [[nodiscard]] bool BackBufferFree() const {
    return !m_bHavePicture || !m_bFlipPending || m_pHvs->FrameCount() != m_nFlipCount;
  }

  /**
   * @brief The HVS channel's frame count, which moves on at each refresh.
   * @return From `0` to `hvs::FrameCountMask`, and `0` again after it.
   */
  [[nodiscard]] unsigned FrameCount() const { return m_pHvs->FrameCount(); }

  /**
   * @brief Waits until a frame handed over at a frame count has had its
   *        refresh (`prvsly::RefreshShown()`), up to 100 ms
   *        (`kFrameTimeout`).
   *
   * The caller asks while no worker shows a frame, since it reads the
   * flip's state. The wait polls the HVS's frame count, as the core has no
   * event that would wake it at a refresh.
   *
   * @param from `FrameCount()` as the frame was handed over.
   * @return `true` once it had its refresh; `false` on a time out, when the
   *         HVS has stopped.
   */
  bool WaitForRefresh(unsigned from) const {
    return WaitUntil([&] { return prvsly::RefreshShown(from, BackBufferFree(), FrameCount()); }, kFrameTimeout);
  }

  /**
   * @brief Shows the back buffer from the next frame on, draws the other one
   *        next, and returns; the next `Begin()` waits until the shown one
   *        is on the screen. Nothing without a picture, and the buffers
   *        don't swap if the HVS can't show the plane.
   * @param drawn The lines drawn into it: only those go from the cache to
   *        memory, cut at the source's last line.
   * @param address Where the HVS reads the back buffer.
   */
  void End(const LineRange &drawn, Address address) {
    if (!m_bHavePicture) {
      return;
    }
    if (drawn.first < m_Plane.src_height) {
      const unsigned lines = std::min(drawn.count, m_Plane.src_height - drawn.first);
      if (lines != 0) {
        CleanCache(Back().subspan(std::size_t{drawn.first} * m_nPitch, std::size_t{m_nPitch} * lines));
      }
    }
    m_Plane.address = address;
    const unsigned now = m_pHvs->FrameCount();
    if (!m_pHvs->Show(m_Plane)) {
      return;
    }
    // The frame under way, now, still reads the other buffer, and the HVS
    // reads this one from the next frame on: the other is free to draw into
    // once the count has moved past now.
    m_nFlipCount = now;
    m_bFlipPending = true;
    m_Pace.Note(now);
    m_nBack = (m_nBack + 1) % kBuffers;
  }

  /**
   * @brief Puts the picture's display list back after the channel restarts:
   *        the buffer last shown, or the background.
   */
  void Reinstall() {
    if (m_bHavePicture && m_Plane.address != 0) {
      m_pHvs->Show(m_Plane);
    } else {
      m_pHvs->ShowBackground();
    }
    m_bFlipPending = false;
    m_Pace.Restart();
  }

  /**
   * @brief The buffer drawn next.
   * @return Its pixels; empty before the first `SetPicture()`.
   */
  [[nodiscard]] std::span<std::uint32_t> Back() const { return m_Buffers.at(m_nBack); }

  /**
   * @brief Which buffer `Begin()` gives next.
   * @return `0` or `1`; the other is on screen.
   */
  [[nodiscard]] unsigned BackBuffer() const { return m_nBack; }

  /**
   * @brief Whether a picture is shown.
   * @return `true` once `SetPicture()` succeeded, unless a mode change has
   *         set it aside; `false` before.
   */
  [[nodiscard]] bool HavePicture() const { return m_bHavePicture; }

  /**
   * @brief Shows the picture or not, around a mode change.
   * @param have `true` for frames shown; `false` shows nothing from
   *         `Begin()` and `End()` until the picture is laid out again.
   */
  void SetHavePicture(bool have) {
    m_bHavePicture = have;
    m_Pace.Restart();
  }

  /**
   * @brief The flips since the last call, by the refreshes since the flip
   *        before each, which starts the count anew; any core.
   * @return The sums (`prvsly::FlipPace::Take()`).
   */
  prvsly::FlipCounts TakeFlipCounts() { return m_Pace.Take(); }

private:
  /// The longest wait for a frame: 100 ms, since a frame takes at most
  /// 1/24 s; more than this and the display has gone.
  static constexpr std::chrono::milliseconds kFrameTimeout{100};
  /// Lines start on 64-byte (cache line) boundaries: `16` pixels, which a
  /// line's pitch is rounded up to.
  static constexpr unsigned kLinePixels = 16;

  /**
   * @brief Gives the picture new buffers.
   *
   * The background is shown first, for up to two frames of 100 ms each, as
   * the old buffers may be on screen; the new ones are black and in memory.
   * Without the memory the log hears `"Not enough memory for the picture"`.
   *
   * @param words The pixels each buffer needs.
   * @param allocate As for `SetPicture()`.
   * @return `false` if there isn't the memory, and no picture is shown;
   *         `true` once the buffers are there.
   */
  template <typename Allocate>
  bool Reallocate(std::size_t words, Allocate allocate) {
    // The buffers may be on screen: show the background until the new ones
    // are drawn.
    const unsigned now = m_pHvs->FrameCount();
    m_pHvs->ShowBackground();
    if (m_pHvs->WaitForChange(now, kFrameTimeout)) {
      m_pHvs->WaitForChange((now + 1) & hvs::FrameCountMask, kFrameTimeout);
    }
    m_Buffers.fill({});
    m_nBufferWords = 0;
    const std::optional<Buffers> buffers = allocate(words);
    if (!buffers) {
      m_bHavePicture = false;
      prvsly::LogLine(kLogSource, LogError) << "Not enough memory for the picture";
      return false;
    }
    for (const std::span<std::uint32_t> buffer : *buffers) {
      std::ranges::fill(buffer, 0);
      CleanCache(buffer);
    }
    m_Buffers = *buffers;
    m_nBufferWords = words;
    m_bFlipPending = false;
    m_Pace.Restart();
    m_Plane.address = 0;  // nothing drawn into the new buffers yet
    return true;
  }

  /**
   * @brief Waits for the next frame, holding the core (`WaitUntil()`).
   * @param from The frame count waited past, `0` to `63`.
   * @return `false` on a time out after 100 ms; `true` once the count moved.
   */
  bool WaitForFlip(unsigned from) {
    return WaitUntil([&] { return m_pHvs->FrameCount() != from; }, kFrameTimeout);
  }

  Hvs *m_pHvs;                           ///< The board's HVS, never null.
  Plane m_Plane;                         ///< The plane shown; its address `0` until a frame is drawn.
  Buffers m_Buffers{};                   ///< The two buffers; empty at the start.
  std::size_t m_nBufferWords = 0;        ///< Pixels allocated, per buffer; `0` at the start.
  unsigned m_nPitch = 0;                 ///< Pixels a line, a multiple of `16`; `0` at the start.
  unsigned m_nBack = 0;                  ///< The buffer drawn next, `0` or `1`; `0` at the start.
  bool m_bFlipPending = false;           ///< The back buffer is on screen until...
  unsigned m_nFlipCount = 0;             ///< ...the frame count moves on from this, `0` to `63`.
  bool m_bHavePicture = false;           ///< A picture is shown; `false` at the start.
  /// Whether the HVS's stop was logged, so it is logged once; `false` at the
  /// start.
  bool m_bTimedOut = false;
  /// The flips by the refreshes between them, against the HVS's frame count
  /// of `0` to `hvs::FrameCountMask`; none counted at the start.
  prvsly::FlipPace m_Pace{hvs::FrameCountMask};
};

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_FRAMES_HPP_
