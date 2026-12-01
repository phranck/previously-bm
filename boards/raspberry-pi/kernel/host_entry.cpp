/**
 * @file host_entry.cpp
 * @brief `host/`'s functions on the Pi, which the emulator calls on core 1.
 *
 * Each passes the call on to the part of the kernel that does the work:
 * the settings (`boards/raspberry-pi/settings/`), the picture and sound
 * (`host_av.hpp`), the input devices (`boards/raspberry-pi/input/`), the
 * log, the SCSI activity LED and the system. A test build's web UI keyboard and mouse
 * (`interface/test-api/testapi.hpp`) join the USB ones here. The `host/`
 * headers say what each call gives on the Pi.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "host/settings.h"
#include "host/clock.h"
#include "host/picture.h"
#include "host/scsi_activity.h"
#include "host/sound_output.h"
#include "host/input.h"
#include "host/networking.h"
#include "host/log.h"
#include "host/spare_core.h"
#include "host/system.h"

#include "boards/raspberry-pi/admin/shown_claim_code.hpp"
#include "boards/raspberry-pi/admin/shown_port.hpp"
#include "boards/raspberry-pi/circle/clock.hpp"
#include "boards/raspberry-pi/circle/core0_call.hpp"
#include "boards/raspberry-pi/circle/core_event.hpp"
#include "boards/raspberry-pi/circle/task_sleep.hpp"
#include "boards/raspberry-pi/kernel/idle_wait.hpp"
#include "boards/raspberry-pi/kernel/pi_kernel.hpp"
#include "boards/raspberry-pi/kernel/log_source.hpp"
#include "boards/raspberry-pi/kernel/shown_board_name.hpp"
#include "boards/raspberry-pi/network/link.hpp"
#include "boards/raspberry-pi/network/name.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "core/memory/span_at.hpp"
#include "core/sound/sound_state.hpp"
#include "interface/admin-board/live_readings.hpp"
#include "interface/test-api/testapi.hpp"
#include "core/text/copy_text.hpp"
#include "core/text/text_line.hpp"
#include "interface/admin-access/claim_code.hpp"

#if PRVSLY_TEST_API
#include "boards/raspberry-pi/storage/card_hold.hpp"
#endif

#include <circle/cputhrottle.h>
#include <circle/machineinfo.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace {

/// How long `prvsly_sleep_us()` waits at a time before it beats `Sleeping`
/// again: `1` ms. A wait never ends sooner than asked. Circle's tasks run on
/// core 0, and core 3 writes the log file, not this core.
constexpr std::chrono::milliseconds kSleepStep{1};

/// The connection's name in front of the address with Ethernet:
/// `"Ethernet"`, as the menu's network status shows it
/// (`prvsly_network_status()`).
constexpr std::string_view kEthernet = "Ethernet";
/// The same for Wi-Fi: `"Wi-Fi"`.
constexpr std::string_view kWifi = "Wi-Fi";
/// The most Wi-Fi networks one scan reports: `32`, the room of
/// `prvsly_wifi_scan()`'s list; the menu asks for `20`.
constexpr std::size_t kScanNetworksMax = 32;
/// The board's name where Circle reads none from the firmware:
/// `"Raspberry Pi"`.
constexpr const char *kUnnamedBoard = "Raspberry Pi";

/**
 * @brief The kernel, for the emulator's calls.
 * @return It; it exists before the emulator starts.
 */
prvsly::Kernel &RunningKernel() { return *prvsly::Kernel::Get(); }

/**
 * @brief The next key change from the USB keyboards, else from a test
 *        build's web UI.
 * @param kernel The kernel.
 * @return The oldest change the keyboards queued; without one, in a test
 *         build, the web UI's; else `std::nullopt`.
 */
std::optional<input::KeyChange> NextKey(prvsly::Kernel &kernel) {
  std::optional<input::KeyChange> change = kernel.GetKeyboards().Next();
#if PRVSLY_TEST_API
  if (!change) {
    change = prvsly::TestApiKeyEvent();
  }
#endif
  return change;
}

/**
 * @brief The output playing, as `prvsly_sound_playing()` tells it.
 * @param port The output, as the sound's state names it; none while nothing
 *        plays.
 * @return `PRVSLY_PLAYS_USB`, `PRVSLY_PLAYS_HDMI` or
 *         `PRVSLY_PLAYS_HEADPHONE_JACK` for the output; `PRVSLY_PLAYS_NOTHING`
 *         for none.
 */
enum prvsly_sound_plays PlaysOf(std::optional<prvsly::SoundPort> port) {
  if (!port) {
    return PRVSLY_PLAYS_NOTHING;
  }
  switch (*port) {
    case prvsly::SoundPort::Usb:
      return PRVSLY_PLAYS_USB;
    case prvsly::SoundPort::Hdmi:
      return PRVSLY_PLAYS_HDMI;
    case prvsly::SoundPort::HeadphoneJack:
      return PRVSLY_PLAYS_HEADPHONE_JACK;
  }
  return PRVSLY_PLAYS_NOTHING;
}

/**
 * @brief The calling core waits for the cores' event (`WaitForEvent()`), and
 *        the wait is its idle time in the admin's figures.
 * @param core The calling core: `prvsly::kSpareCore` in the spare core's
 *        function, `prvsly::kEmulatorCore` on core 1.
 */
void WaitForEventIdle(std::size_t core) {
  const prvsly::IdleWait wait(RunningKernel().GetMeters(), core);
  WaitForEvent();
}

}  // namespace

// host/ fixes these functions' signatures, which are C.
// NOLINTBEGIN(bugprone-easily-swappable-parameters)
extern "C" {

const char *prvsly_setting_text(const char *name, const char *default_value) {
  const prvsly::CardSettings *settings = prvsly::CardSettings::Get();
  return settings != nullptr ? settings->Text(name, default_value) : default_value;
}

int prvsly_setting_int(const char *name, int default_value) {
  const prvsly::CardSettings *settings = prvsly::CardSettings::Get();
  return settings != nullptr ? settings->Integer(name, default_value) : default_value;
}

double prvsly_setting_real(const char *name, double default_value) {
  const prvsly::CardSettings *settings = prvsly::CardSettings::Get();
  return settings != nullptr ? settings->Real(name, default_value) : default_value;
}

int prvsly_setting_set(const char *name, const char *value) {
  prvsly::CardSettings *settings = prvsly::CardSettings::Get();
  return settings != nullptr && settings->Set(name, value) ? 1 : 0;
}

int prvsly_settings_save(void) {
  prvsly::CardSettings *settings = prvsly::CardSettings::Get();
  return settings != nullptr && settings->Save() ? 1 : 0;
}

double prvsly_time(void) { return Seconds(ClockNow()); }

void prvsly_sleep_us(unsigned us) {
  // In small steps, so the watch sees the wait.
  prvsly::Kernel &kernel = RunningKernel();
  const ClockTicks end = ClockNow() + std::chrono::microseconds{us};
  for (;;) {
    kernel.GetCore1Beat().Beat(Core1Stage::Sleeping);
    const ClockTicks now = ClockNow();
    if (now >= end) {
      break;
    }
    const auto step = std::chrono::duration_cast<std::chrono::microseconds>(std::min<ClockTicks>(end - now, kSleepStep));
    // The wait itself is the core's idle time; the beat above is its work.
    const prvsly::IdleWait wait(kernel.GetMeters(), prvsly::kEmulatorCore);
    CTimer::SimpleusDelay(static_cast<unsigned>(step.count()));
  }
}

int prvsly_picture_open(int width, int height, uint16_t **pixels, int *pitch) {
  return RunningKernel().GetAv().VideoInit(width, height, pixels, pitch);
}

int prvsly_picture_open_second(int width, int height, uint16_t **pixels, int *pitch) {
  return RunningKernel().GetAv().VideoOpenSecond(width, height, pixels, pitch);
}

int prvsly_picture_second_shown(void) { return RunningKernel().GetAv().VideoSecondShown() ? 1 : 0; }

void prvsly_picture_view(int x, int y, int w, int h, double aspect) {
  RunningKernel().GetAv().SetView({.left = x, .top = y, .width = w, .height = h, .aspect = aspect});
}

void prvsly_picture_replace(const uint16_t *pixels, int width, int height, uint16_t border) {
  RunningKernel().GetAv().SetReplacement({.pixels = pixels, .width = width, .height = height, .border = border});
}

void prvsly_picture_show(int wait_vsync) { RunningKernel().GetAv().Present(wait_vsync != 0); }

int prvsly_picture_ready(void) { return RunningKernel().GetAv().FrameReady() ? 1 : 0; }

int prvsly_picture_refresh_count(unsigned *count) {
  const std::optional<unsigned> refresh = RunningKernel().GetAv().RefreshCount();
  if (!refresh) {
    return 0;
  }
  *count = *refresh;
  return 1;
}

void prvsly_picture_times(struct prvsly_show_times *times) { *times = RunningKernel().GetAv().TakePresentTimes(); }

void prvsly_display_size(int *width, int *height) {
  const DisplaySize size = RunningKernel().GetAv().Display();
  *width = size.width;
  *height = size.height;
}

int prvsly_display_match_rate(double fps) { return RunningKernel().GetAv().MatchRate(fps) ? 1 : 0; }

int prvsly_display_resolution_choice(void) { return RunningKernel().GetAv().ResolutionChoice() ? 1 : 0; }

unsigned prvsly_sound_open(unsigned /*freq*/, int channels, unsigned latency_frames) {
  // The output plays at its own rate, which the emulator is told.
  return RunningKernel().GetAv().SoundOpen(channels, latency_frames);
}

unsigned prvsly_sound_latency_frames(void) { return RunningKernel().GetAv().SoundLatencyFrames(); }

unsigned prvsly_sound_free_frames(void) { return RunningKernel().GetAv().SoundFreeFrames(); }

void prvsly_sound_write(const int16_t *samples, unsigned frames) { RunningKernel().GetAv().SoundWrite(samples, frames); }

enum prvsly_sound_plays prvsly_sound_playing(char *name, unsigned size) {
  const prvsly::SoundState state = RunningKernel().GetAv().Sound().State();
  if (name != nullptr && size != 0) {
    prvsly::CopyText(state.name.View(), std::span<char>{name, size});
  }
  return PlaysOf(state.port);
}

int prvsly_key_event(int *usage, int *pressed) {
  prvsly::Kernel &kernel = RunningKernel();
  kernel.GetCore1Beat().Beat(Core1Stage::ReadingKeys);
  const std::optional<input::KeyChange> change = NextKey(kernel);
  kernel.GetCore1Beat().Beat(Core1Stage::Emulating);
  if (!change) {
    return 0;
  }
  *usage = change->usage;
  *pressed = change->pressed ? 1 : 0;
  return 1;
}

int prvsly_key_down(int usage) {
  if (usage < 0) {
    return 0;
  }
  bool down = RunningKernel().GetKeyboards().Down(static_cast<unsigned>(usage));
#if PRVSLY_TEST_API
  down = down || prvsly::TestApiKeyDown(usage);
#endif
  return down ? 1 : 0;
}

unsigned prvsly_key_modifiers(void) {
  unsigned modifiers = RunningKernel().GetKeyboards().Modifiers();
#if PRVSLY_TEST_API
  modifiers |= prvsly::TestApiKeyModifiers();
#endif
  return modifiers;
}

int prvsly_mouse_read(int *dx, int *dy, int *buttons) {
  input::Mouse &mouse = RunningKernel().GetMouse();
  input::MouseMotion motion = mouse.Take();
#if PRVSLY_TEST_API
  // A hold of the card the test loop asked for (`card::HoldIfRequested()`), taken here because the input poll reads the
  // mouse on every tick of the NeXT, 200 times a second of its time, and holds no lock of the card. Previous sleeps only
  // while it runs ahead of real time (`Timing_Sync()` in `third_party/previous/src/timing.c`), and without a display a
  // frame comes a few times a second, so neither of those turns comes soon enough.
  prvsly::card::HoldIfRequested();
  // The web UI's mouse is always there in a test build.
  const input::MouseMotion injected = prvsly::TestApiMouseTake();
  motion.dx += injected.dx;
  motion.dy += injected.dy;
  motion.buttons |= injected.buttons;
  const bool connected = true;
#else
  const bool connected = mouse.Connected();
#endif
  *dx = motion.dx;
  *dy = motion.dy;
  *buttons = static_cast<int>(motion.buttons);
  return connected ? 1 : 0;
}

void prvsly_reboot(void) { RunningKernel().Reboot(); }

void prvsly_power_off(void) { RunningKernel().PowerOff(); }

const char *prvsly_network_name(void) {
  static std::array<char, prvsly::TextLine::kLengthMax + 1> name{};
  prvsly::CallOnCore0([&] { prvsly::CopyText(prvsly::NetworkName(), name); });
  return name.data();
}

int prvsly_network_address(char *address, unsigned size) {
  return prvsly::NetworkAddress(std::span<char>{address, size}) ? 1 : 0;
}

int prvsly_admin_claim_code(char *code, unsigned size) {
  std::array<char, prvsly::admin::kClaimCodeDigits> digits{};
  const std::size_t length = prvsly::PublishedClaimCode(digits);
  if (length == 0 || size == 0) {
    return 0;
  }
  prvsly::CopyText(std::string_view{digits.data(), length}, std::span<char>{code, size});
  return 1;
}

unsigned prvsly_admin_port(void) { return prvsly::PublishedAdminPort(); }

void prvsly_network_status(char *text, unsigned size) {
  const std::span<char> out{text, size};
  std::array<char, prvsly::kAddressBytes> address{};
  if (prvsly::NetworkAddress(address)) {
    prvsly::TextLine line;
    line << (prvsly::CurrentNetworkState() == prvsly::NetworkState::EthernetConnected ? kEthernet : kWifi) << ' '
         << address.data();
    prvsly::CopyText(line.View(), out);
  } else {
    prvsly::CopyText(prvsly::NetworkStateText(prvsly::CurrentNetworkState()), out);
  }
}

int prvsly_wifi_scan(struct prvsly_wifi_network *aps, int max) {
  std::array<prvsly::AccessPoint, kScanNetworksMax> found{};
  const std::span<prvsly::AccessPoint> room =
      std::span<prvsly::AccessPoint>{found}.first(std::min<std::size_t>(found.size(), max > 0 ? static_cast<std::size_t>(max) : 0));
  const int count = prvsly::ScanWifi(room, prvsly::SleepAsATask);
  const std::span<prvsly_wifi_network> out{aps, room.size()};
  for (std::size_t index = 0; count > 0 && index < static_cast<std::size_t>(count); ++index) {
    const prvsly::AccessPoint &point = prvsly::At(room, index);
    prvsly_wifi_network &ap = prvsly::At(out, index);
    std::copy_n(point.ssid.begin(), point.ssid_length, std::span{ap.ssid}.begin());
    prvsly::At(std::span{ap.ssid}, point.ssid_length) = '\0';
    ap.ssid_length = static_cast<unsigned>(point.ssid_length);
    ap.signal = point.signal;
    ap.secure = point.secure ? 1 : 0;
  }
  return count;
}

const char *prvsly_board_name(void) {
  const char *name = CMachineInfo::Get()->GetMachineName();
  return name != nullptr ? prvsly::ShownBoardName(name) : kUnnamedBoard;
}

enum prvsly_board prvsly_which_board(void) {
  switch (CMachineInfo::Get()->GetMachineModel()) {
    case MachineModel4B:
      return PRVSLY_BOARD_PI4;
    case MachineModel5:
      return PRVSLY_BOARD_PI5;
    case MachineModelCM4:
      return PRVSLY_BOARD_CM4;
    case MachineModelCM5:
      return PRVSLY_BOARD_CM5;
    default:
      return PRVSLY_BOARD_OTHER;
  }
}

int prvsly_fan_connector(void) {
  const enum prvsly_board board = prvsly_which_board();
  return board == PRVSLY_BOARD_PI5 || board == PRVSLY_BOARD_CM5 ? 1 : 0;
}

void prvsly_cpu_status(unsigned *mhz, unsigned *celsius) {
  // Core 3 asked the firmware for both (`EmulatorCores::Run()`), so core 1 does not wait for it here.
  const prvsly::admin::CachedBoard &board = RunningKernel().GetLiveBoard();
  *mhz = board.ArmMegahertz().value_or(0);
  const std::optional<double> temperature = board.TemperatureCelsius();
  // Whole degrees, half up, as Circle's CPU throttle rounds them (`CCPUThrottle::GetTemperature()`).
  *celsius = temperature && *temperature > 0.0 ? static_cast<unsigned>(std::lround(*temperature)) : 0;
}

unsigned prvsly_arm_megahertz_max(void) {
  // The throttle reads the highest clock once, as the kernel constructs it, so core 1 reads a fixed member here.
  const CCPUThrottle *throttle = CCPUThrottle::Get();
  return throttle != nullptr ? throttle->GetMaxClockRate() / kHzPerMHz : 0;
}

void prvsly_live_readings_tick(void) { prvsly::f12::UpdateLiveReadings(prvsly_time()); }

void prvsly_log(const char *message) { prvsly::LogText(prvsly::kKernelLogSource, LogNotice, message); }

void prvsly_scsi_activity(void) { RunningKernel().GetScsiActivity().Trigger(); }

int prvsly_spare_core_available(void) { return 1; }

int prvsly_spare_core_start(void (*run)(void *context), void *context) {
  if (!RunningKernel().GetSpareTask().Give(run, context)) {
    return 0;
  }
  prvsly::WakeWaitingCores();
  return 1;
}

void prvsly_spare_core_wait(void) { WaitForEventIdle(prvsly::kSpareCore); }

void prvsly_spare_core_wake(void) { prvsly::WakeWaitingCores(); }

void prvsly_emulator_core_wait(void) { WaitForEventIdle(prvsly::kEmulatorCore); }

void prvsly_emulator_core_wake(void) { prvsly::WakeWaitingCores(); }

void prvsly_spare_core_join(void) {
  // The function returns within a few of its rounds once it is told to and woken, so core 1 looks until it has.
  const prvsly::CoreTask &task = RunningKernel().GetSpareTask();
  while (task.Busy()) {
  }
}

int prvsly_spare_core_current(void) { return CMultiCoreSupport::ThisCore() == prvsly::kSpareCore ? 1 : 0; }

}  // extern "C"
// NOLINTEND(bugprone-easily-swappable-parameters)
