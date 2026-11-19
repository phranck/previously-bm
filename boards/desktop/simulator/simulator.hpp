/**
 * @file simulator.hpp
 * @brief The desktop simulator: the desktop board's parts put together,
 *        driven by a script on standard input or by the live page.
 *
 * `host_entry.cpp` passes `host/`'s calls on to it. The emulator's waits and
 * the picture's refreshes move the clock on (`boards/desktop/clock/`); at
 * each display refresh the text being typed gets its next key, and the
 * script's lines for that refresh run (`boards/desktop/script/`), so a test
 * takes the same course every time. In the live mode the clock is the
 * host's, there is no script, and the live page's server
 * (`boards/desktop/live/live_server.hpp`) is polled instead.
 *
 * What it reports goes to the standard error in lines that start `"[sim]"`,
 * and the log's lines start `"[log]"`; `tests/desktop/run.py` reads both.
 * Only the emulator's thread uses it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_DESKTOP_SIMULATOR_SIMULATOR_HPP_
#define PRVSLY_BOARDS_DESKTOP_SIMULATOR_SIMULATOR_HPP_

#include "boards/desktop/clock/sim_clock.hpp"
#include "boards/desktop/input/sim_input.hpp"
#include "boards/desktop/input/us_typing.hpp"
#include "boards/desktop/live/live_server.hpp"
#include "boards/desktop/picture/sim_picture.hpp"
#include "boards/desktop/script/script_line.hpp"
#include "boards/desktop/settings/desktop_settings.hpp"
#include "boards/desktop/sound/sound_pace.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace prvsly::desktop {

/**
 * @brief How the simulator runs, from its environment
 *        (`OptionsFromEnvironment` in `previously_sim.cpp`).
 */
struct SimulatorOptions {
  /// The settings, as `cmdline.txt` gives them: `PRVSLY_CMDLINE`, any text;
  /// empty by default. `DesktopSettings::Load()` reads it, and the settings
  /// file wins over it.
  std::string command_line;
  /// The display's refresh rate, in Hz: `PRVSLY_SIM_REFRESH`, which should
  /// be more than `0`; `SimClock::kDefaultRefreshRate`, `60`, by default and
  /// for a value that isn't a number. The clock starts at it, so it sets how
  /// long a script's frame is.
  double refresh_rate = SimClock::kDefaultRefreshRate;
  /// The display's rate from frame `30` on (`kLaterRefreshFrame`), in Hz:
  /// `PRVSLY_SIM_REFRESH_LATER`, as a video mode changing under the
  /// emulator; `0`, the default, and anything not above `0`, for none.
  /// The live mode leaves it aside.
  double later_refresh_rate = 0.0;
  /// The sound output's rate, in Hz: `PRVSLY_SIM_RATE` from `8000`
  /// (`kLowestSoundRate`) up, as the Pi 4 and 5's HDMI plays `48000`;
  /// `SoundPace::kLatencyRate`, `44100`, by default and for less. The
  /// emulator converts the NeXT's sound to it.
  unsigned sound_rate = SoundPace::kLatencyRate;
  /// The frames the sound output takes at a time: `PRVSLY_SIM_CHUNK` above
  /// `0`, as the Pi 5's HDMI takes `1536`; `0`, the default, plays smoothly.
  unsigned sound_chunk = 0;
  /// The network's address, as dotted text: `PRVSLY_SIM_IP`, given from
  /// frame `100` on (`kAddressFrame`); empty, the default, for no network.
  /// The front end then shows the web UI's address once, and the menu's
  /// network status shows `"Wi-Fi "` and it.
  std::string address;
  /// Whether Wi-Fi seems to run, with four networks around: `true` with
  /// `PRVSLY_SIM_WIFI` set to anything; `false` by default, and
  /// `prvsly_wifi_scan()` then answers `-1`.
  bool wifi = false;
  /// The live page's port: `PRVSLY_SIM_LIVE`, any number but `0`, whose low
  /// 16 bits the live page's server (`LiveServer`) listens on at
  /// `127.0.0.1`. It runs the simulator on the host's time without a script.
  /// `0`, the default, runs the script on standard input.
  int live_port = 0;
};

/**
 * @brief The desktop board, as the emulator sees it through `host/`.
 *
 * `main()` makes the one simulator before the emulator starts, and every
 * `host/` call in `host_entry.cpp` reaches it through `Get()`.
 */
class Simulator {
public:
  /**
   * @brief Sets up the board and reads the settings; the one simulator.
   *
   * Reports `"[sim] settings left out: "` if a setting didn't fit. With a
   * live port it switches the clock to the host's time and the script off,
   * and starts the live page's server (`StartLive()`).
   *
   * @param options How it runs; kept for its lifetime.
   * @throws std::runtime_error If the live page's server can't listen on
   *         the live port; `main()` reports it and ends with `1`.
   */
  explicit Simulator(const SimulatorOptions &options);
  Simulator(const Simulator &) = delete;
  Simulator &operator=(const Simulator &) = delete;
  Simulator(Simulator &&) = delete;
  Simulator &operator=(Simulator &&) = delete;
  ~Simulator() = default;

  /**
   * @brief The one simulator.
   * @return It; `main()` makes it before the emulator starts, and a call
   *         before that has none to give.
   */
  static Simulator &Get();

  /**
   * @brief The clock.
   * @return It; `prvsly_time()` reads it.
   */
  SimClock &Clock() { return m_Clock; }

  /**
   * @brief The settings.
   * @return Them; `prvsly_setting_text()` and the rest of `host/settings.h`
   *         reach them.
   */
  DesktopSettings &Settings() { return m_Settings; }

  /**
   * @brief The keyboard and the mouse.
   * @return Them; the emulator's key and mouse calls reach them, and the
   *         live page's server puts the page's keys and mouse into them.
   */
  SimInput &Input() { return m_Input; }

  /**
   * @brief The picture.
   * @return It; `prvsly_picture_open()` reaches it, and the live page's
   *         server reads its frames from it.
   */
  SimPicture &Picture() { return m_Picture; }

  /**
   * @brief Runs what is due: the script's lines, the text's keys, or the
   *        live page.
   *
   * In the live mode it polls the live page. Otherwise it runs each display
   * refresh the clock has passed since the last call: the typed text's next
   * step, then the script's lines for that refresh. Past frame `2000000`
   * (`kFrameLimit`) it reports `"[sim] frame limit reached"` and ends the
   * program with status `1`. `prvsly_key_event()`, `Sleep()` and `Show()`
   * call it.
   */
  void Tick();

  /**
   * @brief Waits on the clock, and runs what is due meanwhile.
   *
   * `prvsly_sleep_us()` calls it for every wait of the emulator.
   *
   * @param microseconds How long, any `unsigned`.
   */
  void Sleep(unsigned microseconds);

  /**
   * @brief Shows the picture, counts it, and runs what is due.
   *
   * In the live mode each picture shown is a frame, and the clock sleeps to
   * the next refresh if asked. Otherwise the refresh rate becomes
   * `SimulatorOptions::later_refresh_rate` at frame `30` if one is given, and
   * the clock moves to the next refresh or on by `SimClock::kShowSeconds`.
   *
   * @param wait_refresh `true` to wait for the display's next refresh, as
   *        `prvsly_picture_show()` passes it for any value but `0`; `false`
   *        to show at once.
   */
  void Show(bool wait_refresh);

  /**
   * @brief Sets the part of the frame buffer that is shown, and reports it
   *        as `"[sim] view "` with its size, its corner and its aspect to
   *        three places.
   * @param view The part, any; `prvsly_picture_view()` passes the
   *        emulator's.
   * @param aspect Its aspect ratio, any, which is only reported.
   */
  void SetView(const PictureView &view, double aspect);

  /**
   * @brief Opens the sound output, and reports it as `"[sim] sound open: "`
   *        with its channels and its latency in frames.
   * @param channels `1` or `2`; `prvsly_sound_open()` passes `2` for more than
   *        one channel asked for and `1` otherwise.
   * @param latency_frames The frames to keep queued, at
   *        `PRVSLY_SOUND_LATENCY_RATE`, any; the emulator passes `882` to
   *        `22050`.
   * In the live mode the live page's server gets the output's rate, so the
   * page plays the sound at it.
   *
   * @return The output's rate, `SimulatorOptions::sound_rate`, which
   *         `prvsly_sound_open()` gives the emulator.
   */
  unsigned OpenSound(unsigned channels, unsigned latency_frames);

  /**
   * @brief The latency the sound output keeps: the one asked for, at its
   *        rate, since its queue holds whatever it is asked to.
   * @return Frames, at its rate; `0` until `OpenSound()`.
   *         `prvsly_sound_latency_frames()` gives it.
   */
  [[nodiscard]] unsigned SoundLatencyFrames() const { return m_Sound.Capacity(); }

  /**
   * @brief The frames that fit in the sound output's queue now, after it
   *        has played up to the clock's time.
   * @return Frames, from `0` to the latency; `prvsly_sound_free_frames()`
   *         gives it.
   */
  unsigned SoundFreeFrames();

  /**
   * @brief The sound output's channels.
   * @return `1` or `2`; `1` before `OpenSound()`. `prvsly_sound_write()`
   *         counts the samples of its frames by it.
   */
  [[nodiscard]] unsigned SoundChannels() const { return m_Sound.Channels(); }

  /**
   * @brief Queues sound, and passes it on to the live page.
   *
   * The queue plays up to the clock's time first. In the live mode the live
   * page's server also keeps the frames, mixed to mono
   * (`LiveServer::AddSound()`).
   *
   * @param samples The samples, interleaved if stereo, at least @p frames
   *        times the channels of them.
   * @param frames How many frames, from `0` up.
   */
  void WriteSound(std::span<const std::int16_t> samples, unsigned frames);

  /**
   * @brief The network's address, once it is up.
   * @return `SimulatorOptions::address` from frame `100` on, or
   *         `std::nullopt`: no address was given, or it isn't up yet.
   *         `prvsly_network_address()` and `prvsly_network_status()` give
   *         it.
   */
  [[nodiscard]] std::optional<std::string_view> Address() const;

  /**
   * @brief Whether Wi-Fi seems to run.
   * @return `true` if `PRVSLY_SIM_WIFI` asked for it, and
   *         `prvsly_wifi_scan()` then gives four networks; `false` if not.
   */
  [[nodiscard]] bool Wifi() const { return m_Options.wifi; }

  /**
   * @brief Ends the program, as the machine restarting or switching off
   *        does: reports `"[sim] "`, what was asked for and
   *        `" requested at frame "` with the frame, and ends with status `0`.
   * @param what What was asked for: `"reboot"` from `prvsly_reboot()` or
   *        `"power off"` from `prvsly_power_off()`.
   */
  [[noreturn]] void Exit(std::string_view what) const;

  /**
   * @brief Writes a line to the standard error, which
   *        `tests/desktop/run.py` reads.
   * @param line The line, any text, without its line end.
   */
  static void Report(std::string_view line);

private:
  /**
   * @brief Makes the live page's server and has it listen, and reports
   *        `"[live] Previously at http://127.0.0.1:"` with its port.
   * @param port The port, any; `0` takes a free one.
   * @throws std::runtime_error If it can't listen on @p port, as when
   *         another program does.
   */
  void StartLive(std::uint16_t port);

  /**
   * @brief Plays the sound output's queue up to now, and reports it running
   *        dry once a second's sound is written, as `"audio underrun ("`
   *        with the frames short.
   */
  void PlaySound();

  /**
   * @brief Runs the script's lines that are due: those whose frame the
   *        frames run have reached, reading the next line from standard input
   *        once the one before has run, until the input ends.
   */
  void RunScript();

  /**
   * @brief Runs one of the script's lines, as `ScriptCommand` says.
   * @param line The line.
   */
  void Run(const ScriptLine &line);

  /**
   * @brief Saves a screenshot, and reports it as `"saved "` or
   *        `"could not save "` with the path, after the frame.
   * @param path Where, any path; a file there is replaced.
   */
  void Screenshot(const std::string &path);

  /**
   * @brief Reports the sound output's statistics as an `"audio written "`
   *        line, and the pictures shown as a `" frames presented"` line.
   */
  void ReportSound() const;

  /// How it runs, as given to the constructor.
  SimulatorOptions m_Options;
  /// The clock, at `SimulatorOptions::refresh_rate`, on the host's time in
  /// the live mode.
  SimClock m_Clock;
  /// The settings, loaded as the simulator is made.
  DesktopSettings m_Settings;
  /// The keyboard and the mouse; nothing held or moved at the start.
  SimInput m_Input;
  /// The text being typed; none at the start.
  Typist m_Typist;
  /// The picture; no frame buffer at the start.
  SimPicture m_Picture;
  /// The sound output; closed at the start.
  SoundPace m_Sound;
  /// The display refreshes run so far, from `0` up, or in the live mode the
  /// pictures shown; `0` at the start. Script lines, the address and the
  /// later refresh rate count by it.
  long m_nFrame = 0;
  /// The pictures shown so far, from `0` up; `0` at the start. A script's
  /// `audio` line reports it as `" frames presented"`.
  long m_nShown = 0;
  /// The script's line read and not run yet; empty at the start.
  std::string m_ScriptText;
  /// It, read, or `std::nullopt` while no line waits; its argument points
  /// into `m_ScriptText`.
  std::optional<ScriptLine> m_ScriptLine;
  /// Whether the script has no more lines: `false` at the start, `true`
  /// once standard input ends, and from the start in the live mode.
  bool m_bScriptDone = false;
  /// The live page's server, on `m_Input` and `m_Picture`, which are made
  /// before it; there in the live mode only, and `std::nullopt` otherwise.
  std::optional<LiveServer> m_Live;
};

}  // namespace prvsly::desktop

#endif  // PRVSLY_BOARDS_DESKTOP_SIMULATOR_SIMULATOR_HPP_
