/**
 * @file host_entry.cpp
 * @brief `host/`'s functions on the desktop, which the emulator calls.
 *
 * Each passes the call on to the simulator (`simulator.hpp`) or to the part
 * of the desktop board that does the work, as the Pi's `host_entry.cpp`
 * does on the Pi. The `host/` headers say what each call gives on the
 * desktop.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "host/admin.h"
#include "host/clock.h"
#include "host/first_start.h"
#include "host/input.h"
#include "host/log.h"
#include "host/networking.h"
#include "host/picture.h"
#include "host/scsi_activity.h"
#include "host/settings.h"
#include "host/sound_output.h"
#include "host/spare_core.h"
#include "host/system.h"

#include "boards/desktop/network/host_network.hpp"
#include "boards/desktop/simulator/simulator.hpp"
#include "core/memory/span_at.hpp"
#include "core/network/web_address.hpp"
#include "core/settings/settings.h"
#include "core/text/copy_text.hpp"
#include "core/text/text_line.hpp"
#include "interface/admin-board/live_readings.hpp"
#include "interface/admin-frame/start_guard.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string_view>

namespace {

using prvsly::desktop::Simulator;

/// The display's width, as a 720p screen's: `1280` pixels.
/// `prvsly_display_size()` gives it, which the Control Board's Info panel shows
/// and the boot screen is laid out for. Nothing else is laid out by it: the
/// simulator has no window.
constexpr int kDisplayWidth = 1280;
/// The display's height, as a 720p screen's: `720` rows, given as
/// `kDisplayWidth` is.
constexpr int kDisplayHeight = 720;
/// The bytes in a pixel of the frame buffer, RGB565: `2`.
/// `prvsly_picture_open()` gives the emulator the pitch in bytes as
/// `SimPicture::Pitch()` times it.
constexpr int kBytesPerPixel = 2;
/// The machine's name: `"Desktop simulator"`, which the Control Board's Info
/// panel shows as the board.
constexpr const char *kBoardName = "Desktop simulator";

/**
 * @brief A simulated Wi-Fi network with its name's byte identity.
 * @param name Its name, at most `PRVSLY_WIFI_SSID_BYTES - 1` bytes.
 * @param signal Its signal in dBm.
 * @param secure Whether it needs a password.
 * @return The network, including its name length and terminating NUL.
 */
consteval prvsly_wifi_network Network(std::string_view name, int signal, bool secure) {
  prvsly_wifi_network network{};
  std::copy_n(name.begin(), name.size(), std::span{network.ssid}.begin());
  network.ssid_length = static_cast<unsigned>(name.size());
  network.signal = signal;
  network.secure = secure ? 1 : 0;
  return network;
}

/// The Wi-Fi networks that seem to be around with `PRVSLY_SIM_WIFI`, as
/// `prvsly_wifi_scan()` gives them to the menu, which lists them strongest
/// first: `"CoffeeShop"` at `-71` dBm, open; `"StdWiFiPoint"` at `-48` dBm,
/// secure; `"A very long network name, 32 ch."`, `32` characters, the most an SSID has, at `-80`
/// dBm, secure; and `"AppleNet"` at `-60` dBm, open.
constexpr std::array<prvsly_wifi_network, 4> kNetworksAround{{
    Network("CoffeeShop", -71, false),
    Network("StdWiFiPoint", -48, true),
    Network("A very long network name, 32 ch.", -80, true),
    Network("AppleNet", -60, false),
}};

}  // namespace

// host/ fixes these functions' signatures, which are C.
// NOLINTBEGIN(bugprone-easily-swappable-parameters)
extern "C" {

const char *prvsly_setting_text(const char *name, const char *default_value) {
  return Simulator::Get().Settings().Text(name, default_value);
}

int prvsly_setting_int(const char *name, int default_value) { return Simulator::Get().Settings().Integer(name, default_value); }

double prvsly_setting_real(const char *name, double default_value) {
  return Simulator::Get().Settings().Real(name, default_value);
}

int prvsly_setting_set(const char *name, const char *value) { return Simulator::Get().Settings().Set(name, value) ? 1 : 0; }

int prvsly_settings_save(void) { return Simulator::Get().Settings().Save() ? 1 : 0; }

double prvsly_time(void) { return Simulator::Get().Clock().Now(); }

void prvsly_sleep_us(unsigned us) { Simulator::Get().Sleep(us); }

int prvsly_picture_open(int width, int height, uint16_t **pixels, int *pitch) {
  prvsly::desktop::SimPicture &picture = Simulator::Get().Picture();
  if (!picture.Open(width, height)) {
    return 1;
  }
  *pixels = picture.Pixels().data();
  *pitch = picture.Pitch() * kBytesPerPixel;
  return 0;
}

// The simulator has one display, with the cube's or the NeXTdimension's
// picture on it.
int prvsly_picture_open_second(int /*width*/, int /*height*/, uint16_t ** /*pixels*/, int * /*pitch*/) { return 1; }

int prvsly_picture_second_shown(void) { return 0; }

void prvsly_picture_view(int x, int y, int w, int h, double aspect) {
  Simulator::Get().SetView({.left = x, .top = y, .width = w, .height = h}, aspect);
}

void prvsly_picture_replace(const uint16_t *pixels, int width, int height, uint16_t border) {
  Simulator::Get().Picture().SetReplacement({.pixels = pixels, .width = width, .height = height, .border = border});
}

void prvsly_picture_show(int wait_vsync) { Simulator::Get().Show(wait_vsync != 0); }

int prvsly_picture_ready(void) { return 1; }  // The simulator has no display to wait for.

// The simulator's display has no count of its refreshes; its frames are
// paced on the simulated clock.
int prvsly_picture_refresh_count(unsigned * /*count*/) { return 0; }

void prvsly_picture_times(struct prvsly_show_times *times) {
  // Nothing else shares the emulator's thread.
  *times = {};
}

void prvsly_display_size(int *width, int *height) {
  *width = kDisplayWidth;
  *height = kDisplayHeight;
}

int prvsly_display_match_rate(double /*fps*/) { return 0; }

int prvsly_display_resolution_choice(void) { return 0; }

unsigned prvsly_sound_open(unsigned /*freq*/, int channels, unsigned latency_frames) {
  // The output plays at its own rate, which the emulator is told.
  return Simulator::Get().OpenSound(channels > 1 ? 2U : 1U, latency_frames);
}

unsigned prvsly_sound_latency_frames(void) { return Simulator::Get().SoundLatencyFrames(); }

unsigned prvsly_sound_free_frames(void) { return Simulator::Get().SoundFreeFrames(); }

void prvsly_sound_write(const int16_t *samples, unsigned frames) {
  Simulator &simulator = Simulator::Get();
  simulator.WriteSound(std::span<const int16_t>{samples, std::size_t{frames} * simulator.SoundChannels()}, frames);
}

enum prvsly_sound_plays prvsly_sound_playing(char *name, unsigned size) {
  if (name != nullptr && size != 0) {
    prvsly::CopyText({}, std::span<char>{name, size});
  }
  return PRVSLY_PLAYS_NOTHING;
}

int prvsly_key_event(int *usage, int *pressed) {
  Simulator &simulator = Simulator::Get();
  simulator.Tick();
  const std::optional<input::KeyChange> change = simulator.Input().Next();
  if (!change) {
    return 0;
  }
  *usage = change->usage;
  *pressed = change->pressed ? 1 : 0;
  return 1;
}

int prvsly_key_down(int usage) { return usage >= 0 && Simulator::Get().Input().Down(static_cast<unsigned>(usage)) ? 1 : 0; }

unsigned prvsly_key_modifiers(void) { return Simulator::Get().Input().Modifiers(); }

int prvsly_mouse_read(int *dx, int *dy, int *buttons) {
  const std::optional<input::MouseMotion> motion = Simulator::Get().Input().TakeMouse();
  if (!motion) {
    return 0;
  }
  *dx = motion->dx;
  *dy = motion->dy;
  *buttons = static_cast<int>(motion->buttons);
  return 1;
}

void prvsly_reboot(void) { Simulator::Get().Exit("reboot"); }

void prvsly_power_off(void) { Simulator::Get().Exit("power off"); }

const char *prvsly_network_name(void) {
  return prvsly_hostname(Simulator::Get().Settings().Text(PRVSLY_SETTING_HOSTNAME, nullptr));
}

int prvsly_network_address(char *address, unsigned size) {
  const std::optional<std::string_view> found = Simulator::Get().Address();
  if (!found) {
    return 0;
  }
  prvsly::CopyText(*found, std::span<char>{address, size});
  return 1;
}

int prvsly_admin_claim_code(char * /*code*/, unsigned /*size*/) { return 0; }  // The desktop simulator runs no admin.

// The desktop simulator runs no admin, and answers as the Pi's admin on its own port would, so the web UI's notification shows at PRVSLY_SIM_IP as on a Pi.
unsigned prvsly_admin_port(void) { return prvsly::kAdminPort; }

void prvsly_network_status(char *text, unsigned size) {
  const std::optional<std::string_view> address = Simulator::Get().Address();
  prvsly::TextLine line;
  if (address) {
    line << "Wi-Fi " << *address;
  } else {
    line << "Off";
  }
  prvsly::CopyText(line.View(), std::span<char>{text, size});
}

int prvsly_wifi_scan(struct prvsly_wifi_network *networks, int max) {
  if (!Simulator::Get().Wifi()) {
    return -1;
  }
  const std::span<prvsly_wifi_network> out{networks, max > 0 ? static_cast<std::size_t>(max) : 0};
  const std::size_t count = std::min(out.size(), kNetworksAround.size());
  for (std::size_t index = 0; index < count; ++index) {
    prvsly::At(out, index) = prvsly::At(std::span{kNetworksAround}, index);
  }
  return static_cast<int>(count);
}

int prvsly_tcp_connect(const char *host, const char *port) { return prvsly::desktop::TcpConnect(host, port); }

int prvsly_tcp_recv(int connection, void *buffer, unsigned size) {
  return prvsly::desktop::TcpReceive(connection, std::span<std::byte>{static_cast<std::byte *>(buffer), size});
}

int prvsly_tcp_send(int connection, const void *buffer, unsigned size) {
  return prvsly::desktop::TcpSend(connection, std::span<const std::byte>{static_cast<const std::byte *>(buffer), size});
}

void prvsly_tcp_shutdown(int connection) { prvsly::desktop::TcpShutdown(connection); }

void prvsly_tcp_close(int connection) { prvsly::desktop::CloseSocket(connection); }

int prvsly_udp_open(void) { return prvsly::desktop::UdpOpen(); }

int prvsly_udp_send(int handle, uint32_t ip, unsigned port, const void *data, unsigned size) {
  return prvsly::desktop::UdpSend(handle, {.ip = ip, .port = port},
                                  std::span<const std::byte>{static_cast<const std::byte *>(data), size});
}

int prvsly_udp_recv(int handle, void *buffer, unsigned size, uint32_t *ip, unsigned *port) {
  prvsly::desktop::UdpAddress from{};
  const int received = prvsly::desktop::UdpReceive(handle, std::span<std::byte>{static_cast<std::byte *>(buffer), size}, from);
  *ip = from.ip;
  *port = from.port;
  return received;
}

void prvsly_udp_close(int handle) { prvsly::desktop::CloseSocket(handle); }

int prvsly_dns_server(uint32_t *ip) {
  const std::optional<std::uint32_t> server = prvsly::desktop::HostNameServer();
  if (!server) {
    return 0;
  }
  *ip = *server;
  return 1;
}

int prvsly_run_in_background(void (*fn)(void *arg), void *arg) { return prvsly::desktop::RunInBackground(fn, arg) ? 1 : 0; }

unsigned prvsly_admin_starts(void) { return prvsly::admin::kStartsAfterProof; }

int prvsly_admin_reset_starts(void) { return 1; }

// The desktop simulator runs no admin, so a restart has no sessions to keep.
int prvsly_admin_keep_sessions(void) { return 0; }

// The desktop simulator runs no admin, so no request for a new password is taken.
int prvsly_admin_password_set(const char * /*text*/, unsigned /*length*/) { return 0; }

enum prvsly_admin_password_status prvsly_admin_password_poll(void) { return PRVSLY_ADMIN_PASSWORD_UNAVAILABLE; }

// The desktop simulator runs no admin, so it has no first start.
int prvsly_first_start_read(struct prvsly_first_start * /*out*/) { return 0; }

void prvsly_first_start_retry(void) {}

const char *prvsly_board_name(void) { return kBoardName; }

enum prvsly_board prvsly_which_board(void) { return PRVSLY_BOARD_OTHER; }

int prvsly_fan_connector(void) { return 0; }

// The desktop simulator has no config.txt and no ARM clock to raise, so the Machine panel shows no boost switch.
enum prvsly_arm_boost_state prvsly_arm_boost(void) { return PRVSLY_ARM_BOOST_NONE; }

int prvsly_arm_boost_set(int /*on*/) { return 0; }

void prvsly_cpu_status(unsigned *mhz, unsigned *celsius) {
  // The host's clock and temperature are nothing the NeXT's speed depends on here.
  *mhz = 0;
  *celsius = 0;
}

unsigned prvsly_arm_megahertz_max(void) { return PRVSLY_DESKTOP_ARM_MEGAHERTZ; }

void prvsly_live_readings_tick(void) { prvsly::f12::UpdateLiveReadings(prvsly_time()); }

void prvsly_log(const char *message) {
  prvsly::TextLine line;
  line << "[log] " << message;
  Simulator::Report(line.View());
}

void prvsly_scsi_activity(void) {}

// The simulator takes the same course every time on its one thread, so it has no spare core.
int prvsly_spare_core_available(void) { return 0; }

int prvsly_spare_core_start(void (* /*run*/)(void *context), void * /*context*/) { return 0; }

void prvsly_spare_core_wait(void) {}

void prvsly_spare_core_wake(void) {}

void prvsly_emulator_core_wait(void) {}

void prvsly_emulator_core_wake(void) {}

void prvsly_spare_core_join(void) {}

int prvsly_spare_core_current(void) { return 0; }

}  // extern "C"
// NOLINTEND(bugprone-easily-swappable-parameters)
