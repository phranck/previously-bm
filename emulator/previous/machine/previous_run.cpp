/**
 * @file previous_run.cpp
 * @brief Previous started and run on the emulator's thread, and its main
 *        calls (Main_*).
 *
 * Previous's `main.c` runs the CPU on a thread of its own and the SDL front
 * end on the main one. Here the CPU runs on the one thread there is, and
 * every 1 ms of the NeXT's time its core calls `Main_EventHandler()`, which
 * keeps the NeXT to real time (`timing.c`'s `Timing_Sync()` sleeps while the
 * NeXT is ahead). Every fifth call, every 5 ms, gives the front end its turn
 * (`GuiEvent_EventHandler()`, `front_end.cpp`), and the four between show a
 * frame where one is due (`prvsly::machine::FrameTurn()`).
 *
 * The NeXT can switch itself off (NeXTSTEP's Power Off, or the power key in
 * its ROM monitor), and its CPU can halt (a ROM that isn't the machine's):
 * the CPU stops, a message says so (`WaitToRestart()`), and its answer starts
 * the NeXT again. Before
 * the CPU runs after a start, a message says where no drive holds the disk
 * the NeXT is set to start from (`AskForStartDisk()`). Only the calls
 * something that is built makes are here, with the reading of the counters
 * the NeXT's speed is measured by (`ReadSpeed()`), whose m68k counter and
 * clock are Previous's.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/concurrency/turn.hpp"
#include "core/memory/span_at.hpp"
#include "core/next/next_dialog.hpp"
#include "core/storage/shared_files.hpp"
#include "core/text/copy_text.hpp"
#include "core/text/text_line.hpp"
#include "emulator/previous/dimension/i860.hpp"
#include "emulator/previous/host/ethernet_reading.h"
#include "emulator/previous/input/next_input.h"
#include "emulator/previous/machine/disk_tally.hpp"
#include "emulator/previous/machine/machine_internal.hpp"
#include "emulator/previous/machine/machine_rules.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "emulator/previous/machine/state.hpp"
#include "emulator/previous/network/next_network.h"
#include "emulator/previous/profile/profile.h"
#include "host/clock.h"
#include "host/log.h"
#include "host/profiler.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>

#include <configuration.h>
#include <host.h>
// Previous's headers here declare C functions without saying so.
extern "C" {
#include <cycInt.h>
#include <debugui.h>
#include <dialog.h>
#include <dsp.h>
#include <event.h>
#include <file.h>
// Before ioMem.h, whose "memory.h" is the CPU core's: on the Pi the C
// library has a memory.h of its own, earlier in the search, and m68000.h
// brings the CPU core's through newcpu.h. paths.h is the C library's too,
// so Previous's is named by its folder.
#include <m68000.h>
#include <includes/paths.h>
#include <ioMem.h>
#include <keymap.h>
#include <log.h>
#include <main.h>
#include <snd.h>
#include <timing.h>
}
#include <NextBus.hpp>

/// Whether Previous is to quit: `false` at the start, `true` once
/// `prvsly::machine::Stop()` stops it. Previous's `main.h` declares it, its
/// CPU core stops when it is set, and the run then returns why.
volatile bool bQuitProgram = false;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): Previous's, see above
/// Whether the NeXT runs rather than paused: `false` at the start and while
/// the menu or a wait has it paused, `true` while it runs
/// (`Main_PauseEmulation` and `Main_UnPauseEmulation`). Previous's `main.h`
/// declares it.
volatile bool bEmulationActive = false;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): Previous's, see above

namespace {

/// Why Previous stopped: a sentence and a path, `FILENAME_MAX` and `80`
/// bytes with its NUL; a longer reason is cut.
constexpr std::size_t kStopTextBytes = FILENAME_MAX + 80;
/// `Main_SpeedMsg()`'s text: `32` bytes with its NUL.
constexpr std::size_t kSpeedTextBytes = 32;
/// The ticks from one measure of the speed to the next: `400`, 2 s of the
/// NeXT's time at 5 ms a tick (`kTickMicroseconds`).
constexpr unsigned kSpeedEvents = 400;
/// The time from one tick to the next: `5000` microseconds of the NeXT's
/// time, 200 a second. Each tick polls the input, the network and the
/// display, and syncs the NeXT to real time.
constexpr std::uint64_t kTickMicroseconds = 1000000 / 200;
/// The turns of `Main_EventHandler()` in one tick: `5`. The last of them is
/// the tick, and each of the four before it shows a frame where one is due
/// (`prvsly::machine::FrameTurn()`). Every turn syncs the NeXT to real time.
constexpr unsigned kTurnsPerTick = 5;
/// The time from one turn to the next: `1000` microseconds of the NeXT's
/// time, `kTickMicroseconds` shared by `kTurnsPerTick`.
constexpr std::uint64_t kTurnMicroseconds = kTickMicroseconds / kTurnsPerTick;
static_assert(kTickMicroseconds % kTurnsPerTick == 0, "a tick is a whole number of turns");
/// The time to the first turn after the CPU starts: `1000` microseconds.
constexpr std::uint64_t kFirstTickMicroseconds = 1000;
/// What Previous's paths take its program to be: `"/previous"`, so its data
/// folder is `/` (`BIN2DATADIR` in
/// `emulator/previous/host/include/config.h`).
constexpr const char *kPathsName = "/previous";
/// Why, where nobody said: `"Previous stopped"`.
constexpr const char *kStopped = "Previous stopped";
/// What the log says when the NeXT switched itself off:
/// `"the NeXT switched itself off"`. `tests/pi/dialogwatch.py` (through
/// `SWITCHED_OFF` in `tests/pi/testloop.py`) and `tests/desktop/run.py` look
/// for it.
constexpr const char *kSwitchedOffLine = "the NeXT switched itself off";
/// What the log says when the NeXT is switched off at once, as asked
/// (`prvsly::machine::SwitchOffNow()`): `"the NeXT is switched off at once, as asked"`.
constexpr const char *kSwitchedOffNowLine = "the NeXT is switched off at once, as asked";

/** @brief Where the run is; only the emulator's thread touches it, and it
 *         publishes the run for the admin after each change (`PublishProgress()`). */
struct Run {
  /// The NeXT switched itself off: `true` from `Main_RequestQuit()` until
  /// the run takes it up; `false` at the start.
  bool switched_off = false;
  /// Its CPU halted: `true` from `Main_Halt()` until the run takes it up;
  /// `false` at the start.
  bool halted = false;
  /// The NeXT runs, switched on (`prvsly::machine::NextRuns()`): `true` from
  /// the run's first start until it switches itself off or halts, and again
  /// once it starts again; `false` at the start.
  bool running = false;
  /// How often the NeXT was started, each cold reset counted
  /// (`Main_SpeedReset()`), from `0` at the start up; the admin tells a NeXT
  /// that was switched on again by it (`prvsly::machine::RunProgress::starts`).
  unsigned starts = 0;
  /// When the NeXT was last started, in `prvsly_time()`'s seconds; `0.0` at
  /// the start (`prvsly::machine::RunProgress::switched_on_at`).
  double switched_on_at = 0.0;
  /// Why Previous stopped, the first reason `prvsly::machine::Stop()` was
  /// given; empty at the start.
  std::array<char, kStopTextBytes> stop{};
  /// When the speed was last measured, in Previous's microseconds of real
  /// time; `0` at the start.
  std::uint64_t speed_time = 0;
  /// The CPU's cycles then; `0` at the start.
  std::uint64_t speed_cycles = 0;
  /// The NeXT's speed over the last measure, a share of the real machine's,
  /// `1.0` for its speed; `1.0` at the start.
  double speed = 1.0;
  /// `Main_SpeedMsg()`'s text, as `"33MHz/"`; empty at the start.
  std::array<char, kSpeedTextBytes> speed_text{};
  /// The ticks since the speed was last measured, from `0` to
  /// `kSpeedEvents`; `0` at the start.
  unsigned events = 0;
  /// The turns since the last tick, from `0` to `kTurnsPerTick`; `0` at the
  /// start. `Main_EventHandler()` ticks on the turn that reaches
  /// `kTurnsPerTick`.
  unsigned turns = 0;
};

/// The run.
Run s_Run;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the NeXT's one run, see above

/**
 * @brief Why Previous stopped.
 * @return The first reason given, or `kStopped`.
 */
const char *StopText() {
  return s_Run.stop.front() != '\0' ? s_Run.stop.data() : kStopped;
}

/** @brief Publishes where the run is for the admin, with the dialog the NeXT
 *         waits in (`prvsly::machine::NoteRunProgress()`); after each change
 *         of `s_Run.running`, `s_Run.starts`, `s_Run.switched_on_at` and
 *         `bQuitProgram`. */
void PublishProgress() {
  prvsly::machine::NoteRunProgress({.running = prvsly::machine::NextRuns(),
                                    .ready = s_Run.starts > 0 && !bQuitProgram,
                                    .starts = s_Run.starts,
                                    .switched_on_at = s_Run.switched_on_at});
}

/**
 * @brief Measures how fast the NeXT ran since the last measure, against
 *        Previous's `nCpuFreq`.
 * @param now Previous's real time, in microseconds; the time of the last
 *        measure changes nothing.
 */
void MeasureSpeed(std::uint64_t now) {
  if (now == s_Run.speed_time) {
    return;
  }
  s_Run.speed = prvsly::SpeedFactor(nCyclesMainCounter - s_Run.speed_cycles, ConfigureParams.System.nCpuFreq,
                                    now - s_Run.speed_time);
  s_Run.speed_time = now;
  s_Run.speed_cycles = nCyclesMainCounter;
}

/**
 * @brief The address of the instruction the m68k executes, for the samples of a test build's profiler
 *        (`host/profiler.hpp`).
 *
 * It is `regs.instruction_pc`, which Previous's loops for a 68030 and a 68040 with an MMU (`m68k_run_mmu030()`,
 * `m68k_run_mmu040()`) write before each instruction.
 *
 * @return The address.
 */
std::uint32_t M68kInstructionPc(const void * /*context*/) { return M68000_InstrPC; }

}  // namespace

namespace prvsly::machine {

bool NextRuns() { return s_Run.running && !bQuitProgram; }

SpeedReading ReadSpeed() {
  SpeedReading reading{.uptime_microseconds = host_get_counter(),
                       .m68k_cycles = nCyclesMainCounter,
                       .m68k_megahertz = ConfigureParams.System.nCpuFreq,
                       .i860_cycles = i860_cpu_device::ActiveCyclesRun(),
                       .i860_megahertz = i860_cpu_device::kMegahertz,
                       .i860_halted = i860_cpu_device::ActiveHalted(),
                       .i860_faults = i860_cpu_device::ActiveFaults()};
  prvsly_next_network_read(&reading.network.slirp);
  prvsly_ethernet_read(&reading.network.chip);
  reading.disk = ReadDiskTotals();
  for (std::size_t kind = 0; kind < reading.profile_microseconds.size(); ++kind) {
    At(std::span{reading.profile_microseconds}, kind) =
        MicrosecondsOf(prvsly_profile_total(static_cast<enum prvsly_profile_kind>(kind)));
  }
  return reading;
}

void SwitchOffNow() {
  SetDialog(next::Dialog::SwitchedOff);
  prvsly_log(kSwitchedOffNowLine);
  s_Run.switched_off = true;
  M68000_Stop();
}

void Stop(const char *why) {
  SetDialog(next::Dialog::Stopped);
  if (s_Run.stop.front() == '\0') {
    CopyText(why, s_Run.stop);
  }
  TextLine line;
  line << "Previous stops: " << why;
  prvsly_log(line.CString());
  bQuitProgram = true;
  PublishProgress();
  M68000_Stop();
}

const char *RunPrevious(const char *config_file) {
  // Previous's main(): its settings, the choices made here over them.
  Paths_Init(kPathsName);
  Configuration_SetDefault();
  CopyText(config_file, sConfigFileName);
  bool new_card = false;
  {
    // The admin may be replacing the file just now, which it does holding the same turn.
    const Turn turn = Turn::Take(SharedFilesTurn());
    new_card = !File_Exists(config_file);
    Configuration_Load(nullptr);
  }
  if (new_card) {
    NoteSettingsChanged();  // a card without previous.cfg gets one
    // NeXTSTEP's clock is right only with its Ethernet plugged in, where
    // Previous's time server is (`StartupSettings()`); Previous has it
    // unplugged until the menu's Machine panel plugs it in.
    ConfigureParams.Ethernet.bEthernetConnected = true;
    // Previous's verbose test mode has the ROM show its monitor's window
    // through the whole start (`VERBOSE_POT` in `rtcnvram.c`); the Startup
    // panel's Show ROM Monitor turns it on.
    ConfigureParams.Boot.bVerbose = false;
  }
  // A card's first start puts the NeXT's system and its ROM on the card, which Previous checks for below.
  RunFirstStart();
  StartupSettings();
  Configuration_Apply(true);
  // Its Main_Init().
  if (Log_Init() == 0) {
    return "Previous's log could not be started";
  }
  Keymap_Init();
  M68000_Init();
  // This core runs the m68k from here on, so its samples hold the m68k's instruction.
  prvsly::profiler::SetGuestPc(prvsly::profiler::GuestCpu::M68k, &M68kInstructionPc, nullptr);
  DSP_Init();
  IoMem_Init();
  CycInt_Reset();
  DebugUI_Init();
  Dialog_CheckFiles();
  if (!bQuitProgram) {
    ApplyGuestTimeZone();  // before the NeXT opens its disks
    prvsly_next_cold_reset();
  }
  if (bQuitProgram) {
    return StopText();
  }
  SaveSettingsIfChanged();
  AskForStartDisk();  // reset, and its CPU not yet running
  if (bQuitProgram) {
    return StopText();
  }
  // Its Main_Loop(), and its CPU thread's starting the CPU again.
  Main_UnPauseEmulation();
  SetDialog(next::Dialog::None);
  s_Run.running = true;
  PublishProgress();
  for (;;) {
    CycInt_AddTimeEvent(kFirstTickMicroseconds, 0, EVENT_MAIN_EVENT);
    M68000_Start();
    if (bQuitProgram) {
      return StopText();
    }
    if (s_Run.switched_off || s_Run.halted) {
      s_Run.running = false;
      PublishProgress();
      static_cast<void>(WriteFilesOut());  // a failure stays pending for the next retry
      // The Pi may have waited for this, and then switches off or restarts now; or the NeXT is to start again at once
      // with the settings the Control Board held for it.
      const bool start_at_once = !s_Run.halted && FinishShutdown();
      const enum prvsly_stop stop = s_Run.halted ? PRVSLY_STOP_HALTED : PRVSLY_STOP_SWITCHED_OFF;
      s_Run.switched_off = false;
      s_Run.halted = false;
      // The starts so far, each cold reset counted (`Main_SpeedReset()`): what ended the wait may have started the
      // NeXT itself.
      const unsigned starts_before_wait = s_Run.starts;
      if (start_at_once) {
        prvsly_next_release_keys();  // as the wait lets them go
      } else {
        Main_PauseEmulation(false);
        WaitToRestart(stop);
        Main_UnPauseEmulation();
      }
      // The one start after a stop. A request that ends the wait can start the NeXT itself: a restart, a start from a
      // disk image, or a menu setting that needs the NeXT started again, all of which reset it as they do while it runs
      // (`HandleRequests()`, `prvsly_next_settings_apply()`). Where nothing did, as after a key, the NeXT starts here,
      // with the settings held for its next start where there are any (`StartNext()`). It stops Previous where the
      // NeXT's memory can't be had again.
      if (s_Run.starts == starts_before_wait && !bQuitProgram) {
        StartNext();
      }
      AskForStartDisk();  // reset, and its CPU not yet running
      if (bQuitProgram) {
        return StopText();
      }
      SetDialog(next::Dialog::None);
      s_Run.running = true;
      PublishProgress();
    }
  }
}

}  // namespace prvsly::machine

extern "C" {

int prvsly_next_speed_percent() {
  return prvsly::Percent(s_Run.speed);
}

unsigned prvsly_next_starts() { return s_Run.starts; }

/** @brief The NeXT starts, at each cold reset (Previous's `reset.c`): the
 *         speed is measured again from Previous's real time and the CPU's
 *         cycles now, and the start is counted and its time kept and
 *         published (`prvsly_next_starts()`, `PublishProgress()`). */
void Main_SpeedReset() {
  std::uint64_t real_time = 0;
  std::uint64_t host_time = 0;
  Timing_GetTimes(&real_time, &host_time);
  s_Run.speed_time = real_time;
  s_Run.speed_cycles = nCyclesMainCounter;
  s_Run.switched_on_at = prvsly_time();
  prvsly::machine::SetDialog(prvsly::next::Dialog::Starting);
  ++s_Run.starts;
  PublishProgress();
}

/**
 * @brief The NeXT's speed for Previous's status line, in MHz.
 * @return Previous's `nCpuFreq` times the measured speed, rounded, and
 *         `"MHz/"`, as `"33MHz/"`, which the next call writes over.
 */
const char *Main_SpeedMsg() {
  prvsly::TextLine line;
  line << std::lround(ConfigureParams.System.nCpuFreq * s_Run.speed) << "MHz/";
  prvsly::CopyText(line.View(), s_Run.speed_text);
  return s_Run.speed_text.data();
}

/**
 * @brief Pauses the NeXT: its time, its sound and its bus.
 *
 * The front end pauses it for the menu, and the run while it waits to
 * restart it.
 *
 * @return `true` once it is paused; `false` if it was paused already, and
 *         then nothing changes.
 */
bool Main_PauseEmulation(bool /*visualize*/) {
  if (!bEmulationActive) {
    return false;
  }
  bEmulationActive = false;
  Timing_Pause(true);
  Sound_Pause(true);
  NextBus_Pause(true);
  return true;
}

/**
 * @brief Lets the NeXT run again: its bus, its sound and its time.
 * @return `true` once it runs; `false` if it ran already, and then nothing
 *         changes.
 */
bool Main_UnPauseEmulation() {
  if (bEmulationActive) {
    return false;
  }
  NextBus_Pause(false);
  Sound_Pause(false);
  Timing_Pause(false);
  bEmulationActive = true;
  return true;
}

/**
 * @brief The CPU halted, a double bus fault: the wrong ROM for the machine,
 *        for one. Previous asks whether to start it again, which would halt
 *        it at once in that case; here the NeXT stops until the CPU Halted
 *        message is answered.
 *
 * The log hears `"the NeXT's CPU halted"`, and the run shows the message
 * (`WaitToRestart()`).
 */
void Main_Halt() {
  prvsly::machine::SetDialog(prvsly::next::Dialog::Halted);
  prvsly_log("the NeXT's CPU halted");
  s_Run.halted = true;
  M68000_Stop();
}

/** @brief The NeXT switched itself off (`rtcnvram.c`), or Previous's
 *         debugger or a shortcut quit. The log hears `kSwitchedOffLine`, and
 *         the run shows the Switched Off message (`WaitToRestart()`); whether
 *         Previous asks to confirm is left aside. */
void Main_RequestQuit(bool /*confirm*/) {
  prvsly::machine::SetDialog(prvsly::next::Dialog::SwitchedOff);
  prvsly_log(kSwitchedOffLine);
  s_Run.switched_off = true;
  M68000_Stop();
}

/** @brief The CPU core's turn, every 1 ms of the NeXT's time
 *         (`EVENT_MAIN_EVENT`, `kTurnMicroseconds`). Four turns of five show
 *         a frame where one is due (`prvsly::machine::FrameTurn()`); the fifth is the
 *         tick, every 5 ms (`kTickMicroseconds`): the speed every
 *         `kSpeedEvents` ticks, a snapshot the NeXTdimension's i860 took of
 *         a trap to the log (`i860_cpu_device::LogActiveSnapshot()`), and the
 *         front end's turn. Every turn syncs the NeXT to real time, so it
 *         runs at most 1 ms ahead. */
void Main_EventHandler() {
  if (++s_Run.turns < kTurnsPerTick) {
    prvsly::machine::FrameTurn();
  } else {
    s_Run.turns = 0;
    if (++s_Run.events >= kSpeedEvents) {
      std::uint64_t real_time = 0;
      std::uint64_t host_time = 0;
      Timing_GetTimes(&real_time, &host_time);
      MeasureSpeed(real_time);
      s_Run.events = 0;
    }
    i860_cpu_device::LogActiveSnapshot();
    GuiEvent_EventHandler();
  }
  Timing_Sync();
  CycInt_AddTimeEvent(kTurnMicroseconds, 0, EVENT_MAIN_EVENT);
}

}  // extern "C"
