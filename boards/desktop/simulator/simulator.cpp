/**
 * @file simulator.cpp
 * @brief The desktop simulator: see `simulator.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/desktop/simulator/simulator.hpp"

#include "core/next/next_choices.hpp"
#include "core/settings/settings.h"
#include "core/text/text_line.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "emulator/previous/machine/next_settings.hpp"

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>

namespace prvsly::desktop {

namespace {

/// The frame from which the network's address is given: `100`, since the
/// Pi's network takes a moment to come up too. Before it `Address()` gives
/// none, so the front end shows no web UI address and the menu's network
/// status says `"Off"`. In the live mode it counts pictures shown.
constexpr long kAddressFrame = 100;
/// The frame at which a later refresh rate applies: `30`. `Show()` sets
/// the clock to `SimulatorOptions::later_refresh_rate` while the frames run
/// stand at it, as a display whose rate changes under the emulator.
constexpr long kLaterRefreshFrame = 30;
/// The frames a test may run: `2000000`, about nine hours of virtual time
/// at `60` Hz. A test still running past it has gone wrong: `Tick()`
/// reports `"[sim] frame limit reached"` and ends it with `kLimitStatus`.
/// The live mode has no limit.
constexpr long kFrameLimit = 2000000;
/// The microseconds in a second: `1e6`, which `Sleep()` divides the
/// emulator's wait by for the clock.
constexpr double kMicroseconds = 1e6;
/// The exit status of a test that ran past `kFrameLimit`: `1`, against `0`
/// for a script's `quit`, a restart and a switch off.
constexpr int kLimitStatus = 1;
/// The live page's file, by its absolute path, since the simulator runs in
/// the card's folder: `PRVSLY_LIVE_PAGE`, which the build sets to
/// `boards/desktop/live/live_page.html` in the tree
/// (`boards/desktop/live/module.mk`). `StartLive()` gives it to the live
/// page's server, which reads it at each request for `/`.
constexpr const char *kLivePageFile = PRVSLY_LIVE_PAGE;

/// The one simulator: `nullptr` until the constructor sets it, which
/// `main()` does before the emulator starts; `Get()` gives it.
Simulator *s_pThis = nullptr;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): set once, before the emulator starts

/**
 * @brief The text `"[sim] frame N: "` that a report of a frame starts with.
 * @param frame The frame, from `0` up: the frames run so far.
 * @return The line, to be finished by the report.
 */
TextLine FrameReport(long frame) {
  TextLine line;
  line << "[sim] frame " << frame << ": ";
  return line;
}

/**
 * @brief What the Control Board closes with, in the NeXT's settings' terms.
 * @param closing What an `f12` command names.
 * @return `Nothing` for `kClose`, `RestartNext`, `RestartPi` or
 *         `PowerOffPi` for the others.
 */
machine::AfterSettings AfterSettingsOf(F12Closing closing) {
  switch (closing) {
    case F12Closing::kRestartNext:
      return machine::AfterSettings::RestartNext;
    case F12Closing::kRestartPreviously:
      return machine::AfterSettings::RestartPi;
    case F12Closing::kPowerOff:
      return machine::AfterSettings::PowerOffPi;
    case F12Closing::kClose:
      break;
  }
  return machine::AfterSettings::Nothing;
}

/**
 * @brief Closes the Control Board as `ScriptCommand::kF12` says: the machine
 *        after the one set chosen in its Machine panel, its memory left to
 *        the new machine's, and then what @p closing names
 *        (`machine::CloseWithSettings()`).
 * @param closing What the menu closes with.
 */
void CloseF12Menu(F12Closing closing) {
  const machine::NextSettings shown = machine::ReadNextSettings();
  machine::NextSettings chosen = shown;
  chosen.machine = (shown.machine + 1) % next::kMachines.size();
  chosen.memory.reset();
  machine::CloseWithSettings(chosen, shown, AfterSettingsOf(closing));
}

}  // namespace

Simulator::Simulator(const SimulatorOptions &options) : m_Options(options), m_Clock(options.refresh_rate) {
  s_pThis = this;
  const SettingsLeftOut left_out = m_Settings.Load(options.command_line, PRVSLY_SETTINGS_FILE);
  if (left_out.command_line != 0 || left_out.file != 0) {
    TextLine line;
    line << "[sim] settings left out: " << left_out.command_line << " of the command line, " << left_out.file << " of "
         << PRVSLY_SETTINGS_FILE;
    Report(line.View());
  }
  if (options.live_port != 0) {
    m_Clock.UseRealTime();
    m_bScriptDone = true;
    StartLive(static_cast<std::uint16_t>(options.live_port));
  }
}

void Simulator::StartLive(std::uint16_t port) {
  m_Live.emplace(m_Input, m_Picture, kLivePageFile);
  if (!m_Live->Listen(port)) {
    TextLine line;
    line << "[sim] the live page cannot listen on port " << unsigned{port};
    throw std::runtime_error(std::string{line.View()});
  }
  TextLine line;
  line << "[live] Previously at http://127.0.0.1:" << unsigned{m_Live->Port()} << '/';
  Report(line.View());
}

Simulator &Simulator::Get() { return *s_pThis; }

void Simulator::Tick() {
  if (m_Clock.RealTime()) {
    (void)m_Clock.Now();
    if (m_Live) {
      m_Live->Poll();
    }
    return;
  }
  const long due = m_Clock.Refreshes();
  while (m_nFrame < due) {
    ++m_nFrame;
    m_Typist.Step(m_Input);
    RunScript();
  }
  if (m_nFrame > kFrameLimit) {
    Report("[sim] frame limit reached");
    std::exit(kLimitStatus);
  }
}

void Simulator::Sleep(unsigned microseconds) {
  m_Clock.Sleep(microseconds / kMicroseconds);
  Tick();
}

void Simulator::Show(bool wait_refresh) {
  ++m_nShown;
  if (m_Clock.RealTime()) {
    if (wait_refresh) {
      m_Clock.WaitForRefresh();
    }
    ++m_nFrame;
    Tick();
    return;
  }
  if (m_Options.later_refresh_rate > 0.0 && m_nFrame == kLaterRefreshFrame) {
    m_Clock.SetRefreshRate(m_Options.later_refresh_rate);
  }
  if (wait_refresh) {
    m_Clock.WaitForRefresh();
  } else {
    m_Clock.Show();
  }
  Tick();
}

void Simulator::SetView(const PictureView &view, double aspect) {
  m_Picture.SetView(view);
  TextLine line;
  line << "[sim] view " << view.width << 'x' << view.height << " at " << view.left << ',' << view.top << " aspect "
       << Fixed{.value = aspect, .decimals = 3};
  Report(line.View());
}

unsigned Simulator::OpenSound(unsigned channels, unsigned latency_frames) {
  m_Sound.Open({.rate = m_Options.sound_rate, .chunk = m_Options.sound_chunk, .channels = channels, .latency_frames = latency_frames},
               m_Clock.Now());
  TextLine line;
  line << "[sim] sound open: " << channels << " channel(s), " << m_Sound.Capacity() << " frames";
  Report(line.View());
  if (m_Live) {
    m_Live->SetSoundRate(m_Sound.Rate());
  }
  return m_Sound.Rate();
}

unsigned Simulator::SoundFreeFrames() {
  PlaySound();
  return m_Sound.FreeFrames();
}

void Simulator::WriteSound(std::span<const std::int16_t> samples, unsigned frames) {
  PlaySound();
  if (m_Live) {
    m_Live->AddSound(samples.first(std::size_t{frames} * m_Sound.Channels()), m_Sound.Channels());
  }
  m_Sound.Write(samples, frames);
}

std::optional<std::string_view> Simulator::Address() const {
  if (m_Options.address.empty() || m_nFrame < kAddressFrame) {
    return std::nullopt;
  }
  return m_Options.address;
}

void Simulator::Exit(std::string_view what) const {
  TextLine line;
  line << "[sim] " << what << " requested at frame " << m_nFrame;
  Report(line.View());
  std::exit(EXIT_SUCCESS);
}

void Simulator::Report(std::string_view line) {
  std::cerr << line << '\n';
}

void Simulator::PlaySound() {
  const double missing = m_Sound.Play(m_Clock.Now());
  if (missing > 0.0) {
    TextLine line = FrameReport(m_nFrame);
    line << "audio underrun (" << Fixed{.value = missing, .decimals = 0} << " frames short)";
    Report(line.View());
  }
}

void Simulator::RunScript() {
  while (!m_bScriptDone) {
    if (!m_ScriptLine) {
      if (!std::getline(std::cin, m_ScriptText)) {
        m_bScriptDone = true;
        return;
      }
      m_ScriptLine = ReadScriptLine(m_ScriptText);
      continue;
    }
    if (m_nFrame < m_ScriptLine->frame) {
      return;
    }
    const ScriptLine line = *m_ScriptLine;
    Run(line);
    m_ScriptLine.reset();
  }
}

void Simulator::Run(const ScriptLine &line) {
  switch (line.command) {
  case ScriptCommand::kKey:
    if (const std::optional<KeyArgument> key = ReadKeyArgument(line.argument); key && key->usage < input::kUsageCount) {
      (void)m_Input.Push({.usage = static_cast<std::uint8_t>(key->usage), .pressed = key->pressed});
    }
    break;
  case ScriptCommand::kType:
    m_Typist.Start(line.argument);
    break;
  case ScriptCommand::kMouse:
    if (const std::optional<MouseArgument> mouse = ReadMouseArgument(line.argument)) {
      m_Input.Move({.dx = mouse->dx, .dy = mouse->dy, .buttons = mouse->buttons});
    }
    break;
  case ScriptCommand::kShot:
    Screenshot(std::string{line.argument});
    break;
  case ScriptCommand::kAudio:
    ReportSound();
    break;
  case ScriptCommand::kWebUi:
    if (const std::optional<WebUiRequest> request = ReadWebUiRequest(line.argument); request == WebUiRequest::kReboot) {
      prvsly_next_request_power(PRVSLY_POWER_RESTART);
    } else if (request == WebUiRequest::kRebootAtOnce) {
      prvsly_next_request_restart_at_once();
    } else if (request == WebUiRequest::kColdStart) {
      prvsly_next_request_restart();
    }
    break;
  case ScriptCommand::kRun:
    prvsly_next_request_start_from(std::string{line.argument}.c_str());
    break;
  case ScriptCommand::kF12:
    if (const std::optional<F12Closing> closing = ReadF12Closing(line.argument)) {
      CloseF12Menu(*closing);
    }
    break;
  case ScriptCommand::kQuit: {
    TextLine report;
    report << "[sim] quit at frame " << m_nFrame << " (" << Fixed{.value = m_Clock.Now(), .decimals = 2} << " s)";
    Report(report.View());
    std::exit(EXIT_SUCCESS);
  }
  }
}

void Simulator::Screenshot(const std::string &path) {
  TextLine line = FrameReport(m_nFrame);
  if (m_Picture.SaveScreenshot(path.c_str())) {
    line << "saved " << path;
  } else {
    line << "could not save " << path;
  }
  Report(line.View());
}

void Simulator::ReportSound() const {
  const SoundStatistics &statistics = m_Sound.Statistics();
  TextLine line = FrameReport(m_nFrame);
  line << "audio written " << statistics.written << " frames in " << statistics.writes << " writes, queue before write min "
       << Fixed{.value = statistics.min_fill, .decimals = 0} << ", after write max "
       << Fixed{.value = statistics.max_fill, .decimals = 0} << ", underruns " << statistics.underruns
       << ", changing samples " << statistics.changing << ", sound " << statistics.sound << " frames";
  Report(line.View());
  TextLine shown = FrameReport(m_nFrame);
  shown << m_nShown << " frames presented";
  Report(shown.View());
}

}  // namespace prvsly::desktop
