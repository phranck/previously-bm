/**
 * @file display_core.hpp
 * @brief What the Pi 4's and the Pi 5's kms::Display share.
 *
 * Taking over the HVS channel feeding an HDMI port, the double buffered
 * picture on it (`frames.hpp`), and switching the port's video mode to the
 * one the resolution setting asks for (`mode_setter.hpp`). Each board's
 * `Display` brings where its buffers are, the address its HVS reads them
 * at, and whether its HVS can show a plane.
 * `boards/raspberry-pi/picture/kms_screen.cpp` uses one interface for both
 * boards.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_DISPLAY_CORE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_DISPLAY_CORE_HPP_

#include "boards/raspberry-pi/display/dma.hpp"
#include "boards/raspberry-pi/display/frames.hpp"
#include "boards/raspberry-pi/display/log_source.hpp"
#include "boards/raspberry-pi/display/mode_setter.hpp"
#include "boards/raspberry-pi/display/refusal.hpp"
#include "core/hdmi/video_modes.hpp"
#include "core/picture/picture.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "core/settings/settings.h"
#include "core/text/text_line.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace kms {

/**
 * @brief The picture on an HDMI port, through the board's HVS.
 * @tparam Hvs The board's HVS (an HvsChannel).
 * @tparam Plane The board's plane (display_list.hpp's PlaneOf).
 * @tparam ModeSetter The board's mode setter (an HdmiModeSetter).
 */
template <typename Hvs, typename Plane, typename ModeSetter>
class DisplayCore {
public:
  DisplayCore(const DisplayCore &) = delete;
  DisplayCore &operator=(const DisplayCore &) = delete;
  DisplayCore(DisplayCore &&) = delete;
  DisplayCore &operator=(DisplayCore &&) = delete;

  /**
   * @brief The firmware's framebuffer, shown until `Attach()`.
   *
   * A board may carve its buffers out of it (the Pi 5, where the HVS reads
   * the ARM's memory only through it). `av::KmsScreen::Attach` gives it
   * before it attaches.
   *
   * @param framebuffer Its pixels, both pages.
   * @param pitch_bytes Its bytes a line.
   */
  void SetFramebuffer(std::span<std::uint32_t> framebuffer, unsigned pitch_bytes) {
    m_Framebuffer = framebuffer;
    m_nFramebufferPitch = pitch_bytes;
  }

  /**
   * @brief Takes over the HVS channel feeding an HDMI port.
   *
   * Which port: the one asked for, or else as the board's `hvs_output.hpp`
   * chooses. A port asked for that nothing feeds, the kernel starts itself
   * where the board's HVS can (`StartCold()`). The log hears `"HDMI"` with
   * the port, the channel and the mode's size, or a warning that the port
   * asked for, or neither port, is fed by the HVS, which names the check that
   * refused each port tried and the HVS (`WriteRefusals()`), such as
   * `"Neither HDMI port is fed by the HVS (HDMI0: its HVS channel is stopped,
   * HDMI1: its pixel valve is stopped); using the firmware's framebuffer"`.
   *
   * @param only The port to take, `0` for HDMI0 or `1` for HDMI1;
   *        `std::nullopt`, the default, for the board's choice.
   * @param request The mode a port the kernel starts runs, as for
   *        `StartingMode()`; `kStartingRequest` by default.
   * @return `false` if it can't; the firmware's framebuffer stays. `true`
   *         once the channel is the kernel's.
   */
  bool Attach(std::optional<unsigned> only = std::nullopt, const ModeRequest &request = kStartingRequest) {
    const bool taken = m_Hvs.Attach(only) || (only && StartCold(*only, request));
    if (!taken) {
      prvsly::LogLine warning(kLogSource, LogWarning);
      if (only) {
        WriteRefusals(warning << "HDMI" << *only << " is not fed by the HVS", m_Hvs.LastRefusals());
      } else {
        WriteRefusals(warning << "Neither HDMI port is fed by the HVS", m_Hvs.LastRefusals())
            << "; using the firmware's framebuffer";
      }
      return false;
    }
    m_ModeSetter.SetPort(m_Hvs.Port());
    m_bAttached = true;
    prvsly::LogLine(kLogSource, LogNotice) << "HDMI" << m_Hvs.Port() << ", HVS channel " << m_Hvs.Channel()
                                           << ", " << m_Hvs.Width() << 'x' << m_Hvs.Height();
    Attached();
    return true;
  }

  /**
   * @brief The mode's width.
   * @return Pixels a line; `0` before `Attach()`.
   */
  [[nodiscard]] unsigned Width() const { return m_Hvs.Width(); }

  /**
   * @brief The mode's height.
   * @return Lines; `0` before `Attach()`.
   */
  [[nodiscard]] unsigned Height() const { return m_Hvs.Height(); }

  /**
   * @brief The HDMI port the picture is shown on.
   * @return `0` for HDMI0 or `1` for HDMI1, the port `Attach()` took;
   *         meaningless before it.
   */
  [[nodiscard]] unsigned Port() const { return m_Hvs.Port(); }

  /**
   * @brief Shows each frame as a layout says.
   * @param layout The source's size and where and how it is shown.
   * @return `false` before `Attach()`, if out of memory or if the HVS can't
   *         scale it so, and `Pi4Video` then falls back to the framebuffer;
   *         `true` otherwise.
   */
  bool SetPicture(const PictureLayout &layout) {
    if (!m_bAttached) {
      return false;
    }
    return m_Frames.SetPicture(
        layout, [this](std::size_t words) { return Allocate(words); },
        [this](const Plane &plane) { return Fits(plane); });
  }

  /**
   * @brief The buffer to draw the next frame into.
   *
   * Waits until it is off the screen.
   *
   * @return Its pixels and pitch; no pixels if there is no picture.
   */
  FrameTarget BeginFrame() { return m_Frames.Begin(); }

  /**
   * @brief Whether `BeginFrame()` would give its buffer without waiting.
   * @return `true` once the buffer is off the screen, and without a
   *         picture; `false` while the HVS still shows it (`Frames::BackBufferFree`).
   */
  [[nodiscard]] bool BackBufferFree() const { return m_Frames.BackBufferFree(); }

  /**
   * @brief Shows the frame drawn from the next frame on, and returns.
   * @param drawn The lines drawn into it: only those are written from the
   *        cache to memory; none by default.
   */
  void EndFrame(const LineRange &drawn = {}) { m_Frames.End(drawn, HvsAddress(m_Frames.Back())); }

  /**
   * @brief The HVS channel's frame count (`Frames::FrameCount()`).
   * @return From `0` to `hvs::FrameCountMask`; `0` before `Attach()`.
   */
  [[nodiscard]] unsigned FrameCount() const { return m_bAttached ? m_Frames.FrameCount() : 0; }

  /**
   * @brief Waits until a frame handed over at a frame count has had its
   *        refresh (`Frames::WaitForRefresh()`).
   * @param from `FrameCount()` as the frame was handed over.
   * @return `true` once it had its refresh; `false` on a time out, and at
   *         once before `Attach()`.
   */
  bool WaitForRefresh(unsigned from) const { return m_bAttached && m_Frames.WaitForRefresh(from); }

  /**
   * @brief Which buffer `BeginFrame()` gives next.
   * @return `0` or `1`; the other is on screen.
   */
  [[nodiscard]] unsigned BackBuffer() const { return m_Frames.BackBuffer(); }

  /**
   * @brief The flips since the last call, by the refreshes since the flip
   *        before each, which starts the count anew.
   * @return The sums (`Frames::TakeFlipCounts()`); none before `Attach()`.
   */
  prvsly::FlipCounts TakeFlipCounts() { return m_Frames.TakeFlipCounts(); }

  /**
   * @brief Switches to the video mode a request asks for, if it can.
   *
   * The mode `RequestedMode()` gives for the request's size and frame rate.
   * If the display lists none, or the port can't run it, which is logged,
   * the size running stays, at the frame rate if the display lists a mode
   * for it (see `mode_setter.hpp`). The mode running already is logged as
   * `", already running"` and keeps it, with the sound's clock set for it. A
   * port running a mode the mode setter doesn't know starts as a cold one
   * (`StartingMode()`, from the EDID read now). A new size shows the
   * background until the picture is laid out for it again.
   *
   * @param request The frame rate, the sound's sample rate and the size
   *        asked for: `0` lines for the display's preferred mode, `1080`,
   *        `720` or `768`.
   * @return `true` if the mode was changed or started, or a failed change
   *         undone; `false` before `Attach()`, when the mode stayed, and when
   *         a port running an unknown mode runs none of the starting modes.
   */
  bool MatchRate(const ModeRequest &request) {
    if (!m_bAttached) {
      return false;
    }
    const auto reinstall = [this] { m_Frames.Reinstall(); };
    const std::optional<Timing> current = m_ModeSetter.Current();
    if (!current) {
      // A mode the kernel set from a display's EDID is unknown to the mode
      // setter `Pi4Video::TakeDisplays` makes anew for a display plugged in
      // later, which may be another display: the port starts as a cold one.
      const std::optional<Timing> mode = ModeToStart(m_Hvs.Port(), request);
      return mode && SwitchMode(*mode, [&] {
               return m_ModeSetter.Start(m_Hvs, *mode, request.audio_sample_rate, reinstall);
             });
    }
    const std::optional<Timing> wanted = RequestedMode(request, m_ModeSetter.GetEdid());
    if (!wanted || !m_ModeSetter.CanRun(*wanted)) {
      LogNotRequested(request, wanted, *current);
      return m_ModeSetter.KeepSizeMatchRate(m_Hvs, *current, request, reinstall);
    }
    if (SameMode(*wanted, *current)) {
      prvsly::LogLine(kLogSource, LogNotice) << "Video mode " << ModeText(*current).View() << ", already running";
      m_ModeSetter.SetAudioClock(*current, request.audio_sample_rate);
      return false;
    }
    return SwitchMode(*wanted, [&] { return m_ModeSetter.Set(m_Hvs, *wanted, request.audio_sample_rate, reinstall); });
  }

  /**
   * @brief Shows a black screen, before halting: the HVS shows its
   *        background from the next frame on. Nothing before `Attach()`.
   */
  void Blank() {
    if (m_bAttached) {
      m_Hvs.ShowBackground();
    }
  }

  /**
   * @brief Gives the screen back to the firmware: the channel shows the
   *        firmware's list again, as the picture falls back to the
   *        framebuffer. Nothing before `Attach()`.
   */
  void Release() {
    if (m_bAttached) {
      m_Hvs.Restore();
    }
  }

  /**
   * @brief Pairs its HVS with the other HDMI output's, so each keeps its
   *        memory clear of the other's (`PairedHvs::Pair()`).
   *
   * Called before the other output attaches.
   *
   * @param other The other output's display, not this one; it outlives the
   *        pairing or unpairs as it goes.
   */
  void PairHvs(DisplayCore &other) { m_Hvs.Pair(other.m_Hvs); }

protected:
  /// The board's double buffering.
  using BoardFrames = Frames<Hvs, Plane>;
  /// The buffers' pixels.
  using Buffers = typename BoardFrames::Buffers;
  /// The plane's address as the board's HVS reads it.
  using Address = typename BoardFrames::Address;

  DisplayCore() = default;
  ~DisplayCore() = default;

  /**
   * @brief Called once the HVS is taken over; does nothing unless the
   *        board looks at what it found, as the Pi 5 does.
   */
  virtual void Attached() {}

  /**
   * @brief Gives the picture its buffers.
   * @param words The pixels each buffer needs.
   * @return Two buffers, the ones given before freed; `std::nullopt` if
   *         there isn't the memory.
   */
  virtual std::optional<Buffers> Allocate(std::size_t words) = 0;

  /**
   * @brief Whether the HVS can show a plane.
   * @param plane The plane.
   * @return `true` if it can, `false` if not, and the picture isn't shown.
   */
  [[nodiscard]] virtual bool Fits(const Plane &plane) const = 0;

  /**
   * @brief Where the HVS reads a buffer.
   * @param buffer The buffer.
   * @return Its address as the HVS reads it.
   */
  [[nodiscard]] virtual Address HvsAddress(std::span<const std::uint32_t> buffer) const = 0;

  /** @brief How big each buffer is, and the heap block it starts. */
  struct HeapBuffer {
    std::size_t words = 0;  ///< The pixels the buffer holds; `0` by default.
    /// The bytes of its heap block, at least those pixels' `4` bytes each;
    /// `0` by default. The Pi 5 rounds it up to `4096`.
    std::size_t bytes = 0;
  };

  /**
   * @brief Gives two buffers from the heap, the ones given before freed.
   * @param size How big each buffer and its heap block are.
   * @return The buffers, each at the start of its block below 1 GB;
   *         `std::nullopt` if there isn't the memory, and neither block is
   *         kept.
   */
  std::optional<Buffers> AllocateFromHeap(const HeapBuffer &size) {
    FreeHeap();
    Buffers buffers{};
    for (std::size_t index = 0; index < BoardFrames::kBuffers; index++) {
      m_Heap.at(index) = AllocateDma(size.bytes);
      buffers.at(index) = Pixels(m_Heap.at(index), size.words);
      if (buffers.at(index).empty()) {
        FreeHeap();
        return std::nullopt;
      }
    }
    return buffers;
  }

  /**
   * @brief The firmware's framebuffer.
   * @return What `SetFramebuffer()` gave; empty if nothing.
   */
  [[nodiscard]] std::span<std::uint32_t> Framebuffer() const { return m_Framebuffer; }

  /**
   * @brief The firmware's framebuffer's pitch.
   * @return Its bytes a line; `0` if nothing was given.
   */
  [[nodiscard]] unsigned FramebufferPitch() const { return m_nFramebufferPitch; }

  /**
   * @brief The board's HVS, for what only the board asks of it.
   * @return The HVS the picture is shown on.
   */
  [[nodiscard]] const Hvs &BoardHvs() const { return m_Hvs; }

private:
  /**
   * @brief Starts a port nothing feeds, where the board's HVS can take over
   *        a stopped channel (`Hvs::AttachCold`, the Pi 5's).
   *
   * The firmware starts no port without a display at boot on the Pi 5, so
   * a display plugged in later finds it stopped. The mode is the first the
   * port runs of the one asked for, the display's preferred one and 1080p60
   * (`StartingMode()`), from the EDID read over DDC.
   *
   * @param port `0` for HDMI0, `1` for HDMI1.
   * @param request The mode asked for, and the sound's sample rate.
   * @return `false` on a board whose HVS can't, if the HVS can't take the
   *         channel, the port runs none of the modes, which is logged, or
   *         starting it failed; `true` once the port runs, with the HVS's
   *         size that of the mode.
   */
  bool StartCold(unsigned port, const ModeRequest &request) {
    if constexpr (requires(Hvs &hvs, unsigned number) { hvs.AttachCold(number); }) {
      if (!m_Hvs.AttachCold(port)) {
        return false;
      }
      m_ModeSetter.SetPort(port);
      const std::optional<Timing> mode = ModeToStart(port, request);
      return mode && m_ModeSetter.Start(m_Hvs, *mode, request.audio_sample_rate, [this] { m_Frames.Reinstall(); });
    } else {
      return false;
    }
  }

  /**
   * @brief The mode a port the kernel starts runs: the first the port runs
   *        of the one asked for, the display's preferred one and 1080p60
   *        (`StartingMode()`), from the display's EDID (`GetEdid()`).
   * @param port The port, `0` for HDMI0 or `1` for HDMI1, for the log.
   * @param request The mode asked for.
   * @return The mode; `std::nullopt` if the port runs none of them, and the
   *         log hears `"HDMI"`, the port and `" runs none of the modes the
   *         kernel starts"`.
   */
  std::optional<Timing> ModeToStart(unsigned port, const ModeRequest &request) {
    const std::optional<Timing> mode = StartingMode(request, m_ModeSetter.GetEdid(), [this](const Timing &timing) {
      return m_ModeSetter.CanRun(timing);
    });
    if (!mode) {
      prvsly::LogLine(kLogSource, LogWarning) << "HDMI" << port << " runs none of the modes the kernel starts";
    }
    return mode;
  }

  /**
   * @brief Switches the port to a mode, with the picture hidden while its
   *        size changes.
   *
   * A mode of the HVS's size keeps the picture. A mode of another size shows
   * the background until `SetPicture()` lays the picture out for it, since
   * the picture is laid out for the old size; if the switch fails, the port
   * is back at the old size, or as near as it got, and the picture is shown
   * as it was.
   *
   * @tparam Change A callable taking nothing and returning `bool`.
   * @param wanted The mode switched to.
   * @param change Switches the mode: `HdmiModeSetter::Set()` or `Start()`;
   *        `false` if it failed.
   * @return `true`, since the mode was changed or a failed change undone.
   */
  template <typename Change>
  bool SwitchMode(const Timing &wanted, const Change &change) {
    if (wanted.h_active == m_Hvs.Width() && wanted.v_active == m_Hvs.Height()) {
      static_cast<void>(change());
      return true;
    }
    const bool had = m_Frames.HavePicture();
    m_Frames.SetHavePicture(false);
    if (!change()) {
      m_Frames.SetHavePicture(had);
      m_Frames.Reinstall();
    }
    return true;
  }

  /**
   * @brief Logs why the mode a request asks for isn't set: the port can't
   *        run it, the display names no preferred mode, or it lists no mode
   *        of the size at the rate; a size the kernel doesn't know logs
   *        nothing.
   * @param request The request.
   * @param wanted The mode it asks for, if the display lists one; then the
   *        port can't run it.
   * @param current The mode that stays.
   */
  static void LogNotRequested(const ModeRequest &request, const std::optional<Timing> &wanted,
                              const Timing &current) {
    const prvsly::TextLine kept = prvsly::TextLine{} << current.h_active << 'x' << current.v_active;
    if (wanted) {
      LogCannotRun(*wanted, kept);
    } else if (request.lines == PRVSLY_RESOLUTION_AUTO_LINES) {
      LogNoPreferredMode(kept);
    } else if (const std::optional<Size> size = SizeWithLines(request.lines)) {
      LogNoListedMode(*size, request.fps, kept);
    }
  }

  /** @brief Frees the heap blocks `AllocateFromHeap()` gave. */
  void FreeHeap() {
    for (HeapBlock &block : m_Heap) {
      block.reset();
    }
  }

  Hvs m_Hvs;                             ///< The board's HVS.
  ModeSetter m_ModeSetter;               ///< The board's mode setter.
  BoardFrames m_Frames{m_Hvs};           ///< The double buffering on the HVS.
  /// Whether the HVS was taken over; `false` at the start, and every call
  /// but `SetFramebuffer()` and `Attach()` then does nothing.
  bool m_bAttached = false;
  /// The buffers' heap blocks, if from the heap; empty at the start.
  std::array<HeapBlock, BoardFrames::kBuffers> m_Heap;
  /// The firmware's framebuffer; empty until `SetFramebuffer()`.
  std::span<std::uint32_t> m_Framebuffer;
  unsigned m_nFramebufferPitch = 0;                      ///< Its bytes a line; `0` at the start.
};

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_DISPLAY_CORE_HPP_
