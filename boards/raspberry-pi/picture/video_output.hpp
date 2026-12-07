/**
 * @file video_output.hpp
 * @brief The Pi 4 and Pi 5 display, as the kernel and the emulator use it.
 *
 * The emulator draws RGB565 into a buffer this gives it. The picture goes
 * to the screen one of two ways: through the firmware's framebuffer
 * (`framebuffer_screen.hpp`), into which its sharp pixels are copied, or
 * through the kernel's own display driver on the HVS (`kms_screen.hpp`),
 * which takes the picture as it is and scales it. The `video_driver` option
 * chooses, and the HVS falls back to the framebuffer if it can't.
 *
 * Without a display the firmware may give no framebuffer, and the Pi runs
 * headless: the emulator draws into its buffer as before, the admin's
 * screenshots and the screen look read it, and nothing goes to a screen. A
 * wait for a frame's refresh then waits for a refresh on the clock
 * (`core/picture/clock_refresh.hpp`). A display plugged in later is taken
 * by the kernel's display driver where the board's HVS can start its port
 * (`kms::DisplayCore::Attach`), and the picture goes to it from then on.
 *
 * A second display can be shown on the other HDMI output
 * (`second_screen.hpp`), where the board can and a display is plugged in
 * there: the cube's own display beside a NeXTdimension's picture, or the
 * notice that the NeXT has one display.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_PICTURE_VIDEO_OUTPUT_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_PICTURE_VIDEO_OUTPUT_HPP_

#include "boards/raspberry-pi/picture/framebuffer_screen.hpp"
#include "boards/raspberry-pi/picture/kms_screen.hpp"
#include "boards/raspberry-pi/picture/second_screen.hpp"
#include "boards/raspberry-pi/circle/workers.hpp"
#include "core/concurrency/function_job.hpp"
#include "core/picture/replacement.h"
#include "core/picture/shown_picture.hpp"
#include "core/picture/source_picture.hpp"
#include "core/picture/view_layout.hpp"
#include "host/view.hpp"
#include "core/memory/heap_array.hpp"
#include "core/picture/take_port.hpp"

#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>

/**
 * @brief The display of a Pi 4 or Pi 5.
 *
 * `HostAv` holds one (`boards/raspberry-pi/kernel/host_av.hpp`) and passes
 * the emulator's picture calls to it.
 */
class Pi4Video {
public:
  Pi4Video() = default;
  Pi4Video(const Pi4Video &) = delete;
  Pi4Video &operator=(const Pi4Video &) = delete;
  Pi4Video(Pi4Video &&) = delete;
  Pi4Video &operator=(Pi4Video &&) = delete;
  ~Pi4Video() = default;

  /**
   * @brief Which driver puts the picture on the screen: the `video_driver`
   *        option, as `HostAv`'s `VideoDriver()` reads it.
   */
  enum class Driver {
    /// The firmware's framebuffer, scaled by the ARM:
    /// `video_driver=firmware`. The menu offers no resolution.
    Firmware,
    /// The kernel's display lists on the HVS, on the firmware's video mode:
    /// `video_driver=hvs`. The menu offers no resolution, and `MatchRate()`
    /// changes nothing.
    Hvs,
    /// As `Hvs`, with the kernel setting the mode too: `video_driver=kms`,
    /// the default, and anything unknown. Only with it does `MatchRate()`
    /// set a mode and does the menu offer the resolution.
    Kms,
  };

  /**
   * @brief Takes a double buffered framebuffer and, if asked to, the HVS;
   *        core 0, at start up.
   *
   * The framebuffer is the display's size (`QueryDisplaySize()`) and stays
   * as the fall back. With `Hvs` or `Kms` the direct driver takes the HDMI
   * port over, and the log hears `"Picture by the kernel's display lists on
   * the HVS"`; if it can't, the framebuffer shows the picture. With `Kms`
   * the port then runs the mode @p lines asks for at 60 Hz, set from the
   * display's EDID before the emulator places its picture, since the
   * firmware's mode may be one the picture can't be shown in. Where the
   * firmware gives no framebuffer, as without a display, the log hears
   * `"No framebuffer: the NeXT runs without a display"`, and the Pi runs
   * headless until a display plugged in is taken (`TakeDisplays()`). The log
   * is written to the card after each step (`FlushStartupLog()`).
   *
   * @param driver The `video_driver` option.
   * @param lines The `resolution` setting's lines, as `MatchRate()` takes
   *        them, for the mode set with `Kms` until the emulator asks for its
   *        frame rate; unused with the other drivers.
   * @param workers The work queue that converts and shows each frame.
   */
  void Initialize(Driver driver, unsigned lines, prvsly::Workers &workers);

  /**
   * @brief Gives the emulator a buffer to draw into; core 1 (see
   *        `host/picture.h`).
   *
   * The buffer is black, its rows without a gap, and the whole of it is the
   * view until the emulator sets one, at its own aspect. It is there with
   * or without a framebuffer, so the emulator runs headless too.
   *
   * @param width Its pixels a line, more than `0`: the NeXT's `1120`.
   * @param height Its lines, more than `0`: `832`.
   * @param pixels Where the buffer's address goes.
   * @param pitch Where its bytes a line go: @p width times `2`.
   * @return `0`, or `-1` with a side of `0` or less, or without the memory;
   *         @p pixels and @p pitch are then left as they were.
   */
  int Allocate(int width, int height, uint16_t **pixels, int *pitch);

  /**
   * @brief Shows a part of the emulator's picture; core 1.
   *
   * On the HVS the part fills the screen as far as its aspect and the
   * scale allow; in the framebuffer it is the largest whole multiple of its
   * height. A part with a negative edge or a side of `0` or less changes
   * nothing. While a picture is shown in place of the emulator's, the part
   * is kept for when it goes, and without a framebuffer it is kept and
   * shown nowhere.
   *
   * @param view The part and its aspect, as the emulator asks for it: the
   *        NeXT's whole screen, or the menu's `640` by `460`.
   * @param scale The share of the screen it fills, on the side it fills
   *        (the `scale` option): above `0.1` and up to `1.0`, any other
   *        value counting as `1.0` (`av::PlaceView()`).
   */
  void SetView(const HostView &view, double scale);

  /**
   * @brief Shows a picture in place of the emulator's from the next frame on,
   *        or the emulator's again; core 1.
   *
   * The picture stands in the middle of the screen at the largest whole
   * multiple of its size the screen takes, sharp, or shrunk to fit a smaller
   * screen, on the HVS as in the framebuffer; the `scale` setting doesn't
   * apply. Its border color fills the screen around it: the screens show a
   * bordered copy of it (`av::BorderPicture()`), into which its pixels are
   * copied at every frame, so what is drawn into them shows from the next
   * frame on. Without the memory for the copy the screen around it is
   * black. The emulator's buffer and view stay as they are and are laid out
   * again when it goes.
   *
   * @param replacement The picture; one without pixels, or with a side
   *        outside `1` to `PRVSLY_REPLACEMENT_SIDE_MAX`, shows the emulator's
   *        again.
   */
  void SetReplacement(const prvsly_replacement &replacement);

  /**
   * @brief Shows the emulator's picture as it is now; core 1.
   *
   * Does nothing before `Allocate()`. A display that came into a port since
   * the last frame is taken first (`TakeDisplays()`), and where the picture
   * then goes is published for the admin (`Shown()`). The frame's conversion
   * and display run as one job on the shared work queue, and this returns
   * once it is posted.
   * On the HVS a frame the screen already shows is left as it is, and after
   * a mode of another size the view is laid out again first. Without a
   * framebuffer or the HVS nothing is shown.
   *
   * @param wait_vsync `true` for a frame `AwaitRefresh()` waits for: on the
   *        HVS core 1 waits for it there, in the firmware's framebuffer the
   *        worker waits for the vertical blank. `false` for one nothing
   *        waits for.
   */
  void Present(bool wait_vsync);

  /**
   * @brief Waits for the refresh of the frame `Present(true)` posted; core 1,
   *        right after it.
   *
   * On the HVS the wait ends once the HVS has started a frame since the
   * frame was posted and the buffer drawn next is off the screen
   * (`av::KmsScreen::WaitForRefresh()`), up to 100 ms, also when nothing
   * was drawn. In the firmware's framebuffer it ends once the worker is done.
   * Without either it waits for a refresh on the clock
   * (`WaitForClockRefresh()`). Nothing before `Allocate()`.
   *
   * Every part of it polls; `HostAv` counts it as core 1's idle time.
   */
  void AwaitRefresh();

  /**
   * @brief Whether `Present(false)` would show a frame now without waiting;
   *        core 1.
   *
   * On the HVS the buffer drawn next stays on the screen until the frame
   * after the last flip, and `Present()` waits for it. The front end shows
   * its frames only once this answers `true` (`prvsly_picture_ready()`).
   *
   * @return `false` while a worker still reads the current frame, or on the
   *         HVS while the buffer drawn next is still on the screen
   *         (`av::KmsScreen::CanPresent()`); `true` otherwise.
   */
  [[nodiscard]] bool FrameReady() const;

  /**
   * @brief The HVS channel's count of its refreshes; core 1.
   *
   * The front end paces its frames by it (`prvsly_picture_refresh_count()`),
   * and reads it once `FrameReady()` answered `true`, so the wait for the
   * worker, which may drop the kernel's display driver as it falls back to
   * the framebuffer, ends at once.
   *
   * @return From `0` to `hvs::FrameCountMask` with the kernel's display
   *         driver (`av::KmsScreen::FrameCount()`); `std::nullopt` in the
   *         firmware's framebuffer and without a display.
   */
  [[nodiscard]] std::optional<unsigned> RefreshCount() const {
    AwaitPicture();
    return m_Kms ? std::optional<unsigned>{m_Kms->FrameCount()} : std::nullopt;
  }

  /**
   * @brief How the HVS's flips fell on its refreshes since the last call,
   *        which starts the count anew; core 1.
   * @return The sums (`av::KmsScreen::TakeFlipCounts()`); all `0` in the
   *         framebuffer and without a display.
   */
  [[nodiscard]] prvsly::FlipCounts TakeFlipCounts() { return m_Kms ? m_Kms->TakeFlipCounts() : prvsly::FlipCounts{}; }

  /**
   * @brief The screen's size, for the emulator; core 1.
   * @return The mode's size on the HVS, else the display's as the firmware
   *         reported it at the start; `0` by `0` without a framebuffer, so
   *         the boot screen is left out (`interface/boot/boot_front.cpp`).
   */
  [[nodiscard]] kms::Size DisplaySize() const;

  /**
   * @brief Runs the display in the mode the resolution setting asks for, at
   *        a frame rate, if it can, with the `Kms` driver; core 1.
   * @param fps The frames a second the emulator asks for, more than `0`.
   * @param audio_fs The HDMI sound's sample rate, `48000`, for the mode's
   *        audio clock.
   * @param lines `1080` or `720` for that size, `PRVSLY_RESOLUTION_AUTO_LINES`,
   *        `0`, for the display's preferred mode.
   * @return `true` if the mode changed, or a failed change was undone;
   *         `false` without the HVS, with another driver, or if the mode
   *         stayed. A mode of another size has the view laid out again
   *         before the next frame.
   */
  bool MatchRate(double fps, unsigned audio_fs, unsigned lines);

  /**
   * @brief Whether `MatchRate()`'s lines are used.
   * @return `true` with the `Kms` driver while the HVS is in use; `false`
   *         otherwise, also after a fall back to the framebuffer.
   */
  [[nodiscard]] bool ResolutionChoice() const;

  /** @brief Shows a black screen, before halting. */
  void Blank();

  /**
   * @brief Hands core 1 a display plugged into a port; core 0, as
   *        `HostAv::WatchDisplays()` sees it come.
   *
   * The next `Present()` takes the HVS channel feeding that port
   * (`TakeDisplays()`). Where two come before it, the later one counts.
   *
   * @param port `0` for HDMI0, `1` for HDMI1.
   */
  void DisplayCame(unsigned port) { m_nDisplayCame.store(port + 1, std::memory_order_release); }

  /**
   * @brief The port of a display `TakeDisplays()` has taken since the last
   *        call, which forgets it; core 0, each round of
   *        `HostAv::WatchDisplays()`.
   *
   * HDMI sound starts only on a port that sends its packets, which a port
   * the kernel starts does only once its mode runs (`kms::HdmiModeSetter`),
   * so the sound follows a display from here, not from `DisplayCame()`.
   *
   * @return The port `DisplayCame()` named, `0` or `1`, once the frame after
   *         it took the display, with any driver; `std::nullopt` otherwise.
   */
  [[nodiscard]] std::optional<unsigned> TakeDisplayTaken() {
    const unsigned taken = m_nDisplayTaken.exchange(0, std::memory_order_acquire);
    return taken == 0 ? std::nullopt : std::optional<unsigned>{taken - 1};
  }

  /**
   * @brief Hands core 1 a display unplugged from a port; core 0, as
   *        `HostAv::WatchDisplays()` sees it go.
   *
   * The next `Present()` moves the console's picture to the display still
   * plugged in, if it was on that port, or gives up the cube's display there
   * (`TakeDisplays()`). Where two go before it, the later one counts.
   *
   * @param port `0` for HDMI0, `1` for HDMI1.
   */
  void DisplayWent(unsigned port) { m_nDisplayWent.store(port + 1, std::memory_order_release); }

  /**
   * @brief Gives the emulator the second display's buffer, which it fills
   *        with the cube's own display or the notice that the NeXT has one
   *        display (`prvsly_picture_open_second()`); core 1.
   *
   * Only with the kernel's display driver, and where the console's picture
   * is on it, only where the board can show a second picture
   * (`av::KmsScreen::CanShowSecond()`): the Pi 4, and the Pi 5 with its
   * pictures in memory.
   * Without a display at the start the buffer is given too, and
   * `TakeDisplays()` asks the board once a display comes. The buffer is
   * then shown on the other HDMI output from the next frame on while a
   * display is plugged in there. A second call gives the same buffer.
   *
   * @param width Its pixels a line, more than `0`: the NeXT's `1120`.
   * @param height Its lines, more than `0`: `832`.
   * @param pixels Where the buffer's address goes.
   * @param pitch Where its bytes a line go: @p width times `2`.
   * @return `0` once the buffer is there; `-1` with `Driver::Firmware`,
   *         where the board can't show it, with a side of `0` or less, or
   *         without the memory, and
   *         @p pixels and @p pitch are then left as they were.
   */
  int OpenSecond(int width, int height, uint16_t **pixels, int *pitch);

  /**
   * @brief Whether the second display's buffer is shown on the other
   *        output; core 1.
   * @return `true` while it is; `false` otherwise, and before
   *         `OpenSecond()`. The front end fills the buffer only then
   *         (`prvsly_picture_second_shown()`).
   */
  [[nodiscard]] bool SecondShown() const {
    AwaitPicture();
    return m_Second.Port().has_value();
  }

private:
  /**
   * @brief Takes the HVS channel feeding the port a display came into, where
   *        `DisplayCame()` named one since the last frame; core 1, from
   *        `Present()`.
   *
   * The kernel's display lists leave the channel they were on, the firmware's
   * list goes back there, and the channel of the port the display came into
   * is taken; if nothing feeds it, the kernel starts it where the board can,
   * in the mode the last `MatchRate()` asked for or else
   * `kms::kStartingRequest`; failing that, whichever port is fed, else the
   * firmware's framebuffer shows the picture, if there is one. The display's
   * EDID is read anew and the last `MatchRate()` set again, so another
   * display gets its own mode, and the view is laid out again. Nothing with
   * `Driver::Firmware`. With either driver, `TakeDisplayTaken()` names the
   * port from then on.
   *
   * A display that shows the kernel's picture keeps it while it stays
   * plugged in (`PortToShow()`): a display that comes into the other port
   * is then left as it is, the log says so, and `TakeDisplayTaken()` names
   * nothing, so the sound stays too. That display shows the cube's own
   * display where there is one (`FollowSecond()`).
   *
   * A display unplugged from the console's port, named by `DisplayWent()`,
   * moves the console's picture to a display still plugged into another
   * port, and the sound follows it. Where each picture goes is
   * `PlanConsole()` and `PlanSecond()` (`core/watch/display_plan.hpp`).
   */
  void TakeDisplays();

  /**
   * @brief The port the console's picture is shown on.
   * @return It, `0` or `1`; `std::nullopt` while the direct driver shows it
   *         on none.
   */
  [[nodiscard]] std::optional<unsigned> ConsolePort() const;

  /**
   * @brief Where the console's picture goes now, which `Present()` publishes
   *        for the admin (`prvsly::PublishPicture()`); core 1, while no
   *        worker shows a frame.
   * @return The kernel's display driver's port and mode's size; the
   *         firmware's framebuffer's size with `prvsly::kFirmwarePort`; or
   *         none sent without either.
   */
  [[nodiscard]] prvsly::ShownPicture Shown() const;

  /**
   * @brief Shows the cube's own display where `PlanSecond()` says: on the
   *        first port other than the console's a display is plugged into,
   *        or gives its output back where there is none, the board can't, or
   *        the emulator has no buffer for it; core 1, from `TakeDisplays()`,
   *        while no worker shows a frame.
   * @param renew The port a display just came into, taken anew if it is the
   *        one the cube's display is on, so another display gets its own
   *        mode; `std::nullopt` for none.
   */
  void FollowSecond(std::optional<unsigned> renew);

  /**
   * @brief Moves the console's picture to a port, the cube's display given
   *        up first so the console's memory goes clear of nothing it holds;
   *        taken with `TakeConsole()`, and `TakeDisplayTaken()` names the
   *        port it went to.
   * @param port The port, `0` or `1`; failing it, whichever port is fed.
   */
  void MoveConsole(unsigned port);

  /**
   * @brief Takes a port for the console's picture in the one order every
   *        screen takes its port (`prvsly::TakePort()`): the port, then the
   *        last `MatchRate()`'s mode, or at the start the one `Initialize()`
   *        asked for (`SetMode()`), then the view laid out in it.
   * @param port The port, `0` or `1`, failing it whichever port is fed;
   *        `std::nullopt` for the board's choice, as at the start.
   * @return `true` with a port taken and the view laid out, or none to lay
   *         out yet; `false` where no port could be taken or the picture
   *         went to the framebuffer.
   */
  bool TakeConsole(std::optional<unsigned> port);

  /**
   * @brief The kernel's display driver on the HVS, taken over.
   * @param only The HDMI port to take, `0` or `1`; `std::nullopt` for the
   *        board's choice (`av::KmsScreen::Attach()`).
   * @return It, after the log heard `"Picture by the kernel's display lists
   *         on the HVS"`; null if it can't take a port.
   */
  [[nodiscard]] std::unique_ptr<av::KmsScreen> AttachKms(std::optional<unsigned> only);

  /**
   * @brief Sets the mode the last `MatchRate()` asked for, or at the start
   *        the one `Initialize()` asked for; a mode of another size is laid
   *        out again before the next frame.
   *
   * @return As `MatchRate()`: `true` if the mode changed, or a failed change
   *         was undone; `false` without the HVS, with another driver than
   *         `Driver::Kms`, before any `MatchRate()`, or if the mode stayed.
   */
  bool SetMode();

  /**
   * @brief What the screens show: the picture in place of the emulator's,
   *        whole and bordered where there was the memory, while there is
   *        one, else the emulator's picture and the view.
   * @return It, for the screens.
   */
  [[nodiscard]] av::SourcePicture Source() const;

  /**
   * @brief Whether the picture in place of the emulator's is shown bordered.
   * @return `true` while there is one and its bordered copy is laid out for
   *         it; `false` otherwise.
   */
  [[nodiscard]] bool Bordered() const;

  /** @brief Lays the bordered copy out for the screen's size and the picture
   *         in place of the emulator's, and fills it with its border color;
   *         without one, or without the memory, there is none. */
  void FitBorder();

  /** @brief Copies the picture in place of the emulator's into the middle of
   *         its bordered copy; nothing while it isn't shown bordered. */
  void CopyIntoBorder();

  /**
   * @brief Whether a picture is shown in place of the emulator's.
   * @return `true` while `SetReplacement()` gave one; `false` otherwise.
   */
  [[nodiscard]] bool Replaced() const;

  /**
   * @brief How large `Source()`'s view is made.
   * @param fit How large the emulator's view is made: `Fill` on the HVS,
   *        `WholeMultiples` in the framebuffer.
   * @return The emulator's view's height, aspect and scale with @p fit; for a
   *         picture in place of it, its height, its own aspect, the whole
   *         screen and whole multiples, so it stays sharp.
   */
  [[nodiscard]] av::ViewRequest Request(av::PictureFit fit) const;

  /**
   * @brief Places `Source()`'s view on the HVS, or in the framebuffer and
   *        clears its pages for it. Nothing for a view of no size.
   */
  void LayOut();

  /**
   * @brief Places the view on the HVS and gives it the picture.
   *
   * The picture fills the screen as far as the aspect and the scale allow,
   * scaled sharply at a whole multiple of the view's height and smoothly at
   * any other, in the port's own mode, which `TakeConsole()` set before.
   * Falls back to the framebuffer if the HVS can't show it, and logs
   * `"Can't show the picture on the HVS; using the framebuffer"`.
   */
  void SetViewKms();

  /**
   * @brief Shows the picture on the HVS from the next refresh on, without
   *        waiting for it; nothing when the screen already shows it.
   */
  void PresentKms();

  /**
   * @brief Shows the picture in the framebuffer.
   * @param wait_vsync `true` to wait for the vertical blank.
   */
  void PresentFramebuffer(bool wait_vsync);

  /** @brief Converts and shows the posted frame; a worker core. */
  void PresentOnWorker();

  /**
   * @brief Waits on core 1 for the next refresh of a display that refreshes
   *        on the clock alone, `prvsly::kClockRefreshHz` times a second on a
   *        grid from the last one (`prvsly::NextClockRefresh()`), as
   *        `AwaitRefresh()` waits without a framebuffer.
   */
  void WaitForClockRefresh();

  /** @brief Runs the picture job; the work queue calls it. @param context This `Pi4Video`. */
  static void RunPictureJob(void *context);

  /** @brief Waits until no worker reads the picture or changes the display. */
  void AwaitPicture() const { while (!m_PictureJob.Idle()) {} }

  /// The `video_driver` option, from `Initialize()`; `Driver::Firmware` at
  /// the start.
  Driver m_Driver = Driver::Firmware;
  /// The display's size, as the firmware reported it at the start; `0` by
  /// `0` at first and without a framebuffer.
  kms::Size m_Display;

  av::FramebufferScreen m_Framebuffer;   ///< The firmware's framebuffer.
  /// Whether `Initialize()` took it; `false` at the start and without a
  /// display, and the picture is then laid out and shown only on the HVS,
  /// once a display plugged in is taken.
  bool m_bHaveFramebuffer = false;
  /// When the last refresh on the clock was due, in ticks of Circle's
  /// clock (`WaitForClockRefresh()`); `0`, none yet, at the start.
  std::uint64_t m_nClockRefresh = 0;
  /// The direct display driver, when it is in use; none with
  /// `Driver::Firmware`, when it can't take the port, and after a fall back.
  std::unique_ptr<av::KmsScreen> m_Kms;

  /// The emulator's RGB565 picture; none before `Allocate()`.
  prvsly::HeapArray<std::uint16_t> m_Source;
  unsigned m_nSourceWidth = 0;                ///< Its pixels a line; `0` at first.
  av::ViewRect m_View;                        ///< The part of it shown; none at first.
  /// The last `SetView()`'s aspect; `av::kSquareAspect`, `1.0`, at the start.
  double m_fAspect = av::kSquareAspect;
  /// The last `SetView()`'s scale; `1.0`, the whole screen, at the start.
  double m_fScale = 1.0;

  /// Whether `SetViewKms()` runs again at the next frame: `true` after a
  /// mode of another size, `false` at the start and once it ran.
  bool m_bKmsResize = false;
  /// The last `MatchRate()`'s request, which `TakeDisplays()` sets again on
  /// the display that came; with `Driver::Kms` the resolution setting's at
  /// 60 Hz from `Initialize()` on, none with the other drivers.
  std::optional<kms::ModeRequest> m_Rate;
  /// The port a display came into, plus one, as `DisplayCame()` gives it on
  /// core 0 and `TakeDisplays()` takes it on core 1; `0`, none, at the start
  /// and once taken.
  std::atomic<unsigned> m_nDisplayCame{0};
  /// The port `TakeDisplays()` took on core 1, plus one, which
  /// `TakeDisplayTaken()` takes on core 0; `0`, none, at the start and once
  /// taken.
  std::atomic<unsigned> m_nDisplayTaken{0};
  /// The port a display was unplugged from, plus one, as `DisplayWent()`
  /// gives it on core 0 and `TakeDisplays()` takes it on core 1; `0`, none,
  /// at the start and once taken.
  std::atomic<unsigned> m_nDisplayWent{0};
  /// Whether the next `TakeDisplays()` looks for a display for the cube's
  /// own display: `true` once `OpenSecond()` gave its buffer, `false` at the
  /// start and once it looked. Core 1 only.
  bool m_bSecondCheck = false;
  /// The cube's own display on the other output; not shown at the start.
  /// Core 1 shows it and gives it back while no worker shows a frame, and
  /// the picture's worker draws it after the console's frame.
  av::SecondScreen m_Second;

  /// The picture in place of the emulator's, from `SetReplacement()`; none,
  /// all zeroed, at the start.
  prvsly_replacement m_Replacement{};
  /// Its bordered copy, `m_BorderedLayout`'s size, which the screens show in
  /// its place; none at the start, without a picture, and without the
  /// memory.
  prvsly::HeapArray<std::uint16_t> m_Bordered;
  /// The bordered copy's size and the picture's place in it
  /// (`av::BorderPicture()`); none at the start.
  av::Bordered m_BorderedLayout;

  /// The work queue, from `Initialize()`; never null once a frame can be shown.
  prvsly::Workers *m_pWorkers = nullptr;
  /// The frame a worker converts and shows; idle whenever core 1 may change the source again.
  prvsly::FunctionJob m_PictureJob{RunPictureJob, this};
  /// Whether the posted frame waits for the vertical blank on its worker:
  /// only in the firmware's framebuffer; `false` at the start.
  bool m_bWaitVsync = false;
  /// The HVS's frame count as the last frame was posted, which
  /// `AwaitRefresh()` waits past; `0` at the start and without the HVS.
  unsigned m_nRefreshFrom = 0;
};

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_PICTURE_VIDEO_OUTPUT_HPP_
