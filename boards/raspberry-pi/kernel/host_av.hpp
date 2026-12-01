/**
 * @file host_av.hpp
 * @brief The emulator's picture and sound on the Pi.
 *
 * What `host/picture.h`'s and `host/sound_output.h`'s functions do. The Pi
 * 4 and 5 show the picture through the firmware's framebuffer or the
 * kernel's own display driver, and play sound through Circle's USB audio,
 * HDMI and PWM drivers (`boards/raspberry-pi/sound/`, `host_av_pi4.cpp`). `host_av.cpp`
 * holds `Present()`, which does not depend on the display.
 *
 * The display and sound are set up on core 0 at start up, and core 0
 * switches the sound's output as USB sound devices come and go
 * (`AttachUsbSound()`). Everything else is the emulator's, on core 1, and
 * tells core 0's watch (`core1_watch.hpp`) what it is doing, but for the
 * sound's write job, which runs on a worker core
 * (`boards/raspberry-pi/circle/workers.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_KERNEL_HOST_AV_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_KERNEL_HOST_AV_HPP_

#include "boards/raspberry-pi/circle/clock.hpp"
#include "boards/raspberry-pi/circle/pi_cores.hpp"
#include "core/picture/replacement.h"
#include "boards/raspberry-pi/display/board/regs.hpp"
#include "core/watch/core1_watch.hpp"
#include "core/watch/plug_watch.hpp"
#include "host/picture.h"
#include "host/view.hpp"
#include "boards/raspberry-pi/log/log_device.hpp"
#include "boards/raspberry-pi/settings/card_settings.hpp"

#include <circle/interrupt.h>

#include <chrono>
#include <cstdint>
#include <optional>

#include "boards/raspberry-pi/sound/sound_output.hpp"
#include "boards/raspberry-pi/picture/video_output.hpp"

/**
 * @brief The display's size in pixels, which `prvsly_display_size()` gives
 *        the menu's About.
 */
struct DisplaySize {
  int width = 0;                 ///< Its columns, from `0` up; `0` by default.
  int height = 0;                ///< Its rows, from `0` up; `0` by default.
};

/**
 * @brief The display and the sound output.
 *
 * The kernel holds one (`Kernel::GetAv()`); `host_entry.cpp` passes the
 * emulator's picture and sound calls to it.
 */
class HostAv {
public:
  /**
   * @brief Takes what the picture and sound depend on.
   * @param settings The settings: `video_driver` and `audio_out` at the
   *        start, `scale` with each view, `resolution` with each rate.
   * @param log The log, which `Initialize()` writes out after the display
   *        and after the sound.
   * @param beat Core 1's beat, for core 0's watch.
   * @param workers The work queue the sound's write job goes to.
   * @param meters The cores' meters, which hear core 1's wait for a frame's
   *        refresh as its idle time; they outlive this.
   */
  HostAv(const prvsly::CardSettings &settings, prvsly::LogDevice &log, Core1Beat &beat, prvsly::Workers &workers,
         prvsly::PiCoreMeters &meters);
  HostAv(const HostAv &) = delete;
  HostAv &operator=(const HostAv &) = delete;
  HostAv(HostAv &&) = delete;
  HostAv &operator=(HostAv &&) = delete;
  ~HostAv() = default;

  /**
   * @brief Sets up the display and the sound; core 0, at start up.
   *
   * The display takes `video_driver`, `kms` by default; the sound takes
   * `audio_out`, `auto` by default, at full volume (`kFullVolume` in
   * `host_av_pi4.cpp`). The log is written out after each.
   *
   * Neither can stop the start: without a display the Pi runs headless
   * (`Pi4Video::Initialize()`), and without sound the emulator still runs.
   *
   * @param interrupt Circle's interrupt system, for the sound's DMA.
   */
  void Initialize(CInterruptSystem &interrupt);

  /**
   * @brief Lets the sound follow the USB sound devices plugged in and
   *        removed (`Pi4Sound::Attach()`); core 0, from
   *        `Kernel::AttachUsbDevices()`.
   * @param names Circle's device names, where the USB sound devices are.
   */
  void AttachUsbSound(CDeviceNameService &names) { m_Sound.Attach(names); }

  /**
   * @brief The sound, whose state the admin's status tells
   *        (`Pi4Sound::State()`).
   * @return It; it lives as long as the kernel.
   */
  [[nodiscard]] Pi4Sound &Sound() { return m_Sound; }

  /// How long a port's `HOTPLUG` stays set before its display counts as
  /// come: `1000` ms. No bounce was seen on the devices, and the display's
  /// EDID read well a second after the edge.
  static constexpr std::chrono::milliseconds kDisplayCameHold{1000};
  /// How long a port's `HOTPLUG` stays clear before its display counts as
  /// gone: `1000` ms, as long as a display takes to count as come, so a
  /// display that drops the line for a moment as it changes its mode keeps
  /// its picture.
  static constexpr std::chrono::milliseconds kDisplayWentHold{1000};

  /**
   * @brief Hangs the picture and the sound onto a display plugged into an
   *        HDMI port; core 0, each round of the kernel's loop
   *        (`Kernel::Run()`).
   *
   * Once a port's `HOTPLUG` (`kms::PluggedPorts()`) has been set for
   * `kDisplayCameHold`, after it was seen clear, the log hears `"HDMI1: a
   * display came"` or HDMI0's, the display takes the port at its next frame
   * (`Pi4Video::DisplayCame()`), and once that frame took it
   * (`Pi4Video::TakeDisplayTaken()`), the sound follows it as the `audio_out`
   * setting says (`Pi4Sound::DisplayCame()`). A display plugged in before the start
   * counts only once it was unplugged and plugged in again.
   *
   * Once a port's `HOTPLUG` has been clear for `kDisplayWentHold`, after it
   * was seen set, the log hears `"HDMI1: a display went"` or HDMI0's, and
   * the next frame moves the picture off it to a display still plugged in
   * (`Pi4Video::DisplayWent()`), the sound following as above.
   *
   * @param now The time, on the kernel's clock.
   */
  void WatchDisplays(ClockTicks now);

  /**
   * @brief Gives the emulator its frame buffer (`prvsly_picture_open()`);
   *        core 0's watch hears `SettingUpPicture` meanwhile, and the
   *        display's capture (`TheScreenCapture()`) learns the buffer.
   * @param width Its pixels a row, more than `0`: the NeXT's `1120`.
   * @param height Its rows, more than `0`: `832`.
   * @param pixels Where the buffer's address goes.
   * @param pitch Where its bytes a row go.
   * @return `0`, or `-1` without the memory; a Pi without a display gives
   *         the buffer all the same.
   */
  int VideoInit(int width, int height, std::uint16_t **pixels, int *pitch);

  /**
   * @brief Gives the emulator the buffer the cube's own display is copied
   *        into beside a NeXTdimension's picture
   *        (`prvsly_picture_open_second()`, `Pi4Video::OpenSecond()`); core
   *        0's watch hears `SettingUpPicture` meanwhile, and the cube's
   *        capture (`TheCubeCapture()`) learns the buffer, all of it shown.
   * @param width Its pixels a row, more than `0`: the NeXT's `1120`.
   * @param height Its rows, more than `0`: `832`.
   * @param pixels Where the buffer's address goes.
   * @param pitch Where its bytes a row go.
   * @return `0` once the buffer is there; `-1` where the board can't show a
   *         second picture or without the memory.
   */
  int VideoOpenSecond(int width, int height, std::uint16_t **pixels, int *pitch);

  /**
   * @brief Whether the cube's own display is shown on the other HDMI output
   *        (`prvsly_picture_second_shown()`, `Pi4Video::SecondShown()`).
   * @return `true` while it is; `false` otherwise.
   */
  [[nodiscard]] bool VideoSecondShown() const { return m_Video.SecondShown(); }

  /**
   * @brief Shows a part of the frame buffer (`prvsly_picture_view()`), as
   *        large as the `scale` setting allows, read anew each time; core
   *        0's watch hears `LayingOutPicture` meanwhile, and the display's
   *        capture copies the part.
   * @param view The part and its aspect.
   */
  void SetView(const HostView &view);

  /**
   * @brief Shows a picture in place of the emulator's, or the emulator's
   *        again (`prvsly_picture_replace()`), on the display
   *        (`Pi4Video::SetReplacement()`) and in the display's capture.
   * @param replacement The picture; one without pixels, or with a side
   *        outside `1` to `PRVSLY_REPLACEMENT_SIDE_MAX`, is none.
   */
  void SetReplacement(const prvsly_replacement &replacement);

  /**
   * @brief The display's size (`prvsly_display_size()`).
   * @return The video mode's with the kernel's display driver, else the
   *         display's as the firmware reports it; `0` by `0` without a
   *         display.
   */
  [[nodiscard]] DisplaySize Display();

  /**
   * @brief Runs the display at a frame rate where it can
   *        (`prvsly_display_match_rate()`), at the size the `resolution`
   *        setting, read anew each time, asks for, and with HDMI's audio
   *        clock for `Pi4Sound::kSampleRate`; core 0's watch hears
   *        `SettingVideoMode` meanwhile.
   * @param fps The frames a second the emulator asks for, more than `0`: the
   *        NeXT's `60`.
   * @return `true` if the video mode changed; `false` if it stayed, as it
   *         always does but with `video_driver=kms`.
   */
  bool MatchRate(double fps);

  /**
   * @brief Whether the resolution setting applies
   *        (`prvsly_display_resolution_choice()`).
   * @return `true` on the Pi 4 and 5 with the kernel setting the video mode;
   *         `false` otherwise, and the menu then hides its Resolution.
   */
  [[nodiscard]] bool ResolutionChoice() const;

  /**
   * @brief Posts the frame's worker job and counts the time of each part
   *        (`prvsly_picture_show()`). Circle's tasks run on core 0, and core 3
   *        writes the log file, so no frame waits for the card.
   *
   * A test build first takes up the change its test route asked for between the
   * test card and the NeXT's picture, and the display's capture then copies
   * the frame for a picture the admin waits for
   * (`ScreenCapture::Present()`). Core 0's watch hears `RunningTasks`,
   * `ShowingFrame` and then `Emulating`.
   *
   * @param wait_vsync `true` to wait for the frame's refresh
   *        (`Pi4Video::AwaitRefresh()`), a wait the admin counts as core 1's
   *        idle time; `false` to show the frame and return.
   */
  void Present(bool wait_vsync);

  /**
   * @brief Whether `Present(false)` would show the frame now without waiting
   *        for the display (`prvsly_picture_ready()`).
   * @return As `Pi4Video::FrameReady()`: `false` while the kernel's display
   *         driver still shows the buffer drawn next, `true` otherwise.
   */
  [[nodiscard]] bool FrameReady() const { return m_Video.FrameReady(); }

  /**
   * @brief The display's count of its refreshes
   *        (`prvsly_picture_refresh_count()`).
   * @return As `Pi4Video::RefreshCount()`: the HVS channel's frame count
   *         with the kernel's display driver, `std::nullopt` otherwise.
   */
  [[nodiscard]] std::optional<unsigned> RefreshCount() const { return m_Video.RefreshCount(); }

  /**
   * @brief The time `Present()` spent since the last call
   *        (`prvsly_picture_times()`), which starts the count anew.
   * @return Its parts, in seconds, which the front end logs as shares every
   *         10 s, and how the HVS's flips fell on its refreshes in that time
   *         (`Pi4Video::TakeFlipCounts()`).
   */
  prvsly_show_times TakePresentTimes();

  /**
   * @brief Opens the sound (`prvsly_sound_open()`).
   * @param channels `2` for stereo; any other value is mono.
   * @param latency_frames How much to keep queued, in frames at
   *        `PRVSLY_SOUND_LATENCY_RATE`, any.
   * @return The sample rate it plays at, `48000`, or `0` without sound.
   */
  unsigned SoundOpen(int channels, unsigned latency_frames);

  /**
   * @brief The latency the sound keeps (`prvsly_sound_latency_frames()`).
   * @return Frames at the rate `SoundOpen()` returned; `0` without sound.
   */
  [[nodiscard]] unsigned SoundLatencyFrames() const { return m_Sound.LatencyFrames(); }

  /**
   * @brief How much may be written now (`prvsly_sound_free_frames()`).
   * @return Frames, from `0` to the latency kept; `0` without sound.
   */
  unsigned SoundFreeFrames();

  /**
   * @brief Queues samples (`prvsly_sound_write()`); core 0's watch hears
   *        `WritingSound` meanwhile.
   * @param samples The samples, interleaved if stereo; `NULL` writes
   *        nothing.
   * @param frames How many frames.
   */
  void SoundWrite(const std::int16_t *samples, unsigned frames);

  /**
   * @brief Shows a black screen, before the Pi halts or switches off
   *        (`Kernel::PowerOff`).
   */
  void Blank();

private:
  /** @brief Clock time `Present()` spent in its parts. */
  struct PresentSpent {
    /// The test card's change and the screen's capture; `0` at the start.
    ClockTicks capture{};
    ClockTicks tasks{};          ///< Circle's tasks; `0` at the start.
    ClockTicks picture{};        ///< Showing the picture; `0` at the start.
  };

  /**
   * @brief Shows the frame on this board's display: `Present()`'s last part.
   * @param wait_vsync `true` to wait for its refresh, as core 1's idle time.
   */
  void ShowFrame(bool wait_vsync);

  const prvsly::CardSettings *m_pSettings;  ///< The settings, as given.
  prvsly::LogDevice *m_pLog;     ///< The log, from the constructor.
  Core1Beat *m_pBeat;            ///< Core 1's beat, from the constructor.
  prvsly::Workers *m_pWorkers;   ///< The work queue, from the constructor; never null.
  prvsly::PiCoreMeters *m_pMeters;  ///< The cores' meters, from the constructor; never null.
  /// `Present()`'s time since `TakePresentTimes()`, `0` at the start; core 1
  /// alone writes it and takes it.
  PresentSpent m_Spent;

  Pi4Video m_Video;              ///< The display.
  Pi4Sound m_Sound;              ///< The sound.
  /// The HDMI ports' `HOTPLUG` lines, held for `kDisplayCameHold`; none
  /// counted at the start. Core 0 only (`WatchDisplays()`).
  PlugWatch<kms::Ports.size()> m_Plugs{kDisplayCameHold};
  /// The same lines inverted, held clear for `kDisplayWentHold`, so a port
  /// counts as its display goes; none counted at the start, and a port
  /// without a display at the start counts only once one came and went.
  /// Core 0 only (`WatchDisplays()`).
  PlugWatch<kms::Ports.size()> m_Unplugs{kDisplayWentHold};
};

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_KERNEL_HOST_AV_HPP_
