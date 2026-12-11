/**
 * @file host_av_pi4.cpp
 * @brief The picture and sound on the Pi 4 and 5 (see `host_av.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/kernel/host_av.hpp"

#include "boards/raspberry-pi/display/board/plugged_ports.hpp"
#include "boards/raspberry-pi/kernel/idle_wait.hpp"
#include "boards/raspberry-pi/kernel/log_source.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "core/screenshot/screen_capture.hpp"
#include "core/settings/settings.h"

#include <algorithm>
#include <functional>
#include <optional>
#include <string_view>

namespace {

/// The sound plays at full scale: `100` percent, which `Pi4Sound` turns into
/// a gain that leaves each sample as it is. The `volume` setting, set in the
/// menu, is applied as `emulator/previous/sound/` writes the samples.
constexpr int kFullVolume = 100;

/**
 * @brief The `video_driver` setting.
 * @param settings The settings.
 * @return The driver it names: `hvs` and `firmware` theirs, `kms`, the
 *         default, and anything unknown the kernel's own driver
 *         (`Pi4Video::Driver::Kms`).
 */
Pi4Video::Driver VideoDriver(const prvsly::CardSettings &settings) {
  const std::string_view driver = settings.Text(PRVSLY_SETTING_VIDEO_DRIVER, PRVSLY_SETTING_VIDEO_DRIVER_DEFAULT);
  if (driver == PRVSLY_VIDEO_DRIVER_HVS) {
    return Pi4Video::Driver::Hvs;
  }
  if (driver == PRVSLY_VIDEO_DRIVER_FIRMWARE) {
    return Pi4Video::Driver::Firmware;
  }
  return Pi4Video::Driver::Kms;
}

/**
 * @brief The `audio_out` setting, read by `prvsly_audio_out()`.
 * @param settings The settings.
 * @return Where the sound goes: `Hdmi` for `hdmi`, `Headphones` for `analog`
 *         and `headphones`, `Usb` for `usb`, and `Auto` for `auto`, the
 *         default, and anything unknown.
 */
Pi4Sound::Output SoundOutput(const prvsly::CardSettings &settings) {
  switch (prvsly_audio_out(settings.Text(PRVSLY_SETTING_AUDIO_OUT, PRVSLY_SETTING_AUDIO_OUT_DEFAULT))) {
  case PRVSLY_SOUND_HDMI:
    return Pi4Sound::Output::Hdmi;
  case PRVSLY_SOUND_HEADPHONES:
    return Pi4Sound::Output::Headphones;
  case PRVSLY_SOUND_USB:
    return Pi4Sound::Output::Usb;
  case PRVSLY_SOUND_AUTO:
    break;
  }
  return Pi4Sound::Output::Auto;
}

/**
 * @brief The `resolution` setting's lines.
 * @param settings The settings.
 * @return `1080`, `720` or `768` for that size; `PRVSLY_RESOLUTION_AUTO_LINES`,
 *         `0`, for the display's preferred mode, the default
 *         (`prvsly_resolution_lines()`).
 */
unsigned ResolutionLines(const prvsly::CardSettings &settings) {
  return prvsly_resolution_lines(settings.Text(PRVSLY_SETTING_RESOLUTION, PRVSLY_SETTING_RESOLUTION_DEFAULT));
}

}  // namespace

HostAv::HostAv(const prvsly::CardSettings &settings, prvsly::LogDevice &log, Core1Beat &beat, prvsly::Workers &workers,
               prvsly::PiCoreMeters &meters)
    : m_pSettings(&settings), m_pLog(&log), m_pBeat(&beat), m_pWorkers(&workers), m_pMeters(&meters) {}

void HostAv::Initialize(CInterruptSystem &interrupt) {
  // Display and sound are set up here, on core 0, where Circle's sound
  // drivers have to start (boards/raspberry-pi/sound/sound_output.hpp).
  // Without a display, and without sound, the emulator still runs.
  m_Video.Initialize(VideoDriver(*m_pSettings), ResolutionLines(*m_pSettings), *m_pWorkers);
  m_pLog->Flush();
  m_Sound.Initialize(&interrupt, kFullVolume, SoundOutput(*m_pSettings), *m_pWorkers);
  m_pLog->Flush();
}

int HostAv::VideoInit(int width, int height, std::uint16_t **pixels, int *pitch) {
  m_pBeat->Beat(Core1Stage::SettingUpPicture);
  const int result = m_Video.Allocate(width, height, pixels, pitch);
  if (result == 0) {
    prvsly::TheScreenCapture().SetFrameBuffer({.pixels = *pixels, .pitch_bytes = *pitch, .rows = height});
  }
  m_pBeat->Beat(Core1Stage::Emulating);
  return result;
}

int HostAv::VideoOpenSecond(int width, int height, std::uint16_t **pixels, int *pitch) {
  m_pBeat->Beat(Core1Stage::SettingUpPicture);
  const int result = m_Video.OpenSecond(width, height, pixels, pitch);
  if (result == 0) {
    prvsly::ScreenCapture &cube = prvsly::TheCubeCapture();
    cube.SetFrameBuffer({.pixels = *pixels, .pitch_bytes = *pitch, .rows = height});
    cube.SetView({.left = 0, .top = 0, .width = width, .height = height});
  }
  m_pBeat->Beat(Core1Stage::Emulating);
  return result;
}

void HostAv::SetView(const HostView &view) {
  m_pBeat->Beat(Core1Stage::LayingOutPicture);
  m_Video.SetView(view, m_pSettings->Real(PRVSLY_SETTING_SCALE, PRVSLY_SETTING_SCALE_DEFAULT));
  prvsly::TheScreenCapture().SetView({.left = view.left, .top = view.top, .width = view.width, .height = view.height});
  m_pBeat->Beat(Core1Stage::Emulating);
}

void HostAv::SetReplacement(const prvsly_replacement &replacement) {
  m_Video.SetReplacement(replacement);
  prvsly::TheScreenCapture().SetReplacement(replacement);
}

DisplaySize HostAv::Display() {
  const kms::Size size = m_Video.DisplaySize();
  return {.width = static_cast<int>(size.width), .height = static_cast<int>(size.height)};
}

bool HostAv::MatchRate(double fps) {
  m_pBeat->Beat(Core1Stage::SettingVideoMode);
  // The firmware starts in config.txt's hdmi_mode, or on the Pi 5 in a mode
  // of its own choosing: the mode the setting asks for is set here.
  const bool changed = m_Video.MatchRate(fps, Pi4Sound::kSampleRate, ResolutionLines(*m_pSettings));
  m_pBeat->Beat(Core1Stage::Emulating);
  return changed;
}

bool HostAv::ResolutionChoice() const { return m_Video.ResolutionChoice(); }

void HostAv::ShowFrame(bool wait_vsync) {
  m_Video.Present(wait_vsync);
  if (wait_vsync) {
    // The Control Board, its messages and the refresh measurement wait here
    // between their frames, so the admin shows core 1 idle meanwhile.
    const prvsly::IdleWait wait(*m_pMeters, prvsly::kEmulatorCore);
    m_Video.AwaitRefresh();
  }
}

unsigned HostAv::SoundOpen(int channels, unsigned latency_frames) {
  return m_Sound.Open({.channels = channels, .latency_frames = latency_frames});
}

unsigned HostAv::SoundFreeFrames() { return m_Sound.FreeFrames(); }

void HostAv::SoundWrite(const std::int16_t *samples, unsigned frames) {
  m_pBeat->Beat(Core1Stage::WritingSound);
  m_Sound.Write(samples, frames);
  m_pBeat->Beat(Core1Stage::Emulating);
}

void HostAv::Blank() { m_Video.Blank(); }

void HostAv::WatchDisplays(ClockTicks now) {
  const auto plugged = kms::PluggedPorts();
  if (const std::optional<unsigned> came = m_Plugs.Update(plugged, now)) {
    prvsly::LogLine(prvsly::kKernelLogSource, LogNotice) << "HDMI" << *came << ": a display came";
    m_Video.DisplayCame(*came);
  }
  auto clear = plugged;
  std::ranges::transform(plugged, clear.begin(), std::logical_not<>{});
  if (const std::optional<unsigned> went = m_Unplugs.Update(clear, now)) {
    prvsly::LogLine(prvsly::kKernelLogSource, LogNotice) << "HDMI" << *went << ": a display went";
    m_Video.DisplayWent(*went);
  }
  if (const std::optional<unsigned> taken = m_Video.TakeDisplayTaken()) {
    m_Sound.DisplayCame(*taken);
  }
}
