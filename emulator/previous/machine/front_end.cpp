/**
 * @file front_end.cpp
 * @brief The NeXT's front end on the emulator's thread: its display, the
 *        menu, its files written out, and the waits while it is stopped or
 *        has no disk to start from.
 *
 * Previous's SDL front end has a window and a thread of its own. Here,
 * 200 times a second of the NeXT's time, the CPU core gives the front end
 * its turn (`GuiEvent_EventHandler()`): the keyboards and the mouse go to
 * the NeXT (`emulator/previous/input/`), the network is polled
 * (`emulator/previous/network/`), and once a display refresh what changed of
 * the NeXT's display is copied to the frame buffer
 * (`emulator/previous/screen/`). On the four syncs between two of these
 * turns, 1000 times a second of the NeXT's time in all, the front end shows
 * a frame where one is due (`prvsly::machine::FrameTurn()`), so the frames
 * follow the display's refresh within a millisecond of the NeXT's time
 * rather than at the next 5 ms turn. A frame is due once the display has
 * counted a refresh since the last one, and where it has no count, a
 * refresh on the clock later (`prvsly::FramePacer`). The menu key opens the
 * menu, the NeXT paused. Previous writes the NeXT's disks straight to their
 * images on the card, and the Pi can lose its power at any time, so what the
 * NeXT wrote is
 * pushed out to the card once it has stopped writing for
 * `FileSync::kQuietSeconds`, and `FileSync::kBusySeconds` after the first
 * write that waits while it keeps writing (`core/next/file_sync.hpp`).
 * Every 10 s the log hears how fast the NeXT
 * and a NeXTdimension's i860 run, where the time went
 * (`emulator/previous/profile/`), what the NeXT has written and the gaps
 * between frames and between ticks (`gap_tally.hpp`), each gap of
 * `prvsly::machine::kLongGapSeconds` and more at once. Each tick
 * the counters that speed is measured by are published for the admin, and
 * once a second which of the pictures a test waits for NeXTSTEP shows
 * (`state.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/memory/span_at.hpp"
#include "core/network/web_address.hpp"
#include "core/next/file_sync.hpp"
#include "core/next/next_choices.hpp"
#include "core/next/next_dialog.hpp"
#include "core/next/next_screen.hpp"
#include "core/picture/find_part.hpp"
#include "core/settings/settings.h"
#include "core/text/text_line.hpp"
#include "emulator/previous/host/prefix.h"
#include "emulator/previous/input/next_input.h"
#include "emulator/previous/machine/cockpit.hpp"
#include "emulator/previous/machine/disk_tally.hpp"
#include "emulator/previous/machine/front_calls.h"
#include "emulator/previous/machine/gap_tally.hpp"
#include "emulator/previous/machine/machine_internal.hpp"
#include "emulator/previous/machine/machine_rules.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "emulator/previous/machine/next_settings.hpp"
#include "emulator/previous/machine/second_picture.hpp"
#include "emulator/previous/machine/shown_screen.hpp"
#include "emulator/previous/machine/start_disk.hpp"
#include "emulator/previous/machine/state.hpp"
#include "emulator/previous/network/next_network.h"
#include "emulator/previous/profile/profile.h"
#include "emulator/previous/screen/next_screen.h"
#include "emulator/previous/sound/next_sound.h"
#include "host/clock.h"
#include "host/input.h"
#include "host/log.h"
#include "host/networking.h"
#include "host/picture.h"
#include "host/profiler.hpp"
#include "host/settings.h"
#include "host/system.h"

#include "prvsly_screen_parts.hpp"

#include <unistd.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <optional>
#include <span>
#include <string_view>

// Previous's headers here declare C functions without saying so.
extern "C" {
#include <event.h>
#include <main.h>
}

namespace {

/// RGB565's bytes: `2`, which turns the board's pitch in bytes into pixels.
constexpr int kBytesPerPixel = 2;
/// The refreshes left out before the rate is measured: `3`.
constexpr int kSkippedRefreshes = 3;
/// The refreshes it is measured over: `20`, `21` times taken.
constexpr std::size_t kMeasuredRefreshes = 20;
/// How often the admin's address is looked for, and the speed's seconds
/// counted: every `1.0` second.
constexpr double kSecond = 1.0;
/// How often the NeXT's picture is looked at for what NeXTSTEP shows
/// (`LookAtScreen()`): every `1.0` second, so the admin's state names the
/// Workspace or the Power panel within about a second of its showing.
constexpr double kScreenLookSeconds = 1.0;
/// Bytes in a KiB, for the disk writes the log hears: `1024`.
constexpr std::uint64_t kBytesPerKib = 1024;
/// How often the log hears the speed: every `10` of those seconds.
constexpr unsigned kReportSeconds = 10;
/// The wait, over and over, without a display: `1000000` microseconds, 1 s.
constexpr unsigned kNoDisplaySleepUs = 1000000;
/// How the log's line of the gaps begins (`ReportGaps()`): `"gaps:"`.
constexpr std::string_view kGapsLead = "gaps:";
/// Milliseconds in a second, for a gap the log hears: `1000.0`.
constexpr double kMillisecondsPerSecond = 1000.0;
/// The machine's address as text: `48` bytes with its NUL.
constexpr std::size_t kAddressBytes = 48;
/// The web UI's address as text (`prvsly::WebAddress()`): `64` bytes, the
/// scheme, a machine's address of `kAddressBytes`, a port and `/`.
constexpr std::size_t kWebAddressBytes = 64;
/// What `prvsly_admin_port()` answers while no admin listens: `0`, which no
/// admin listens on, so no address is shown then.
constexpr unsigned kNoAdminPort = 0;
/// The admin's claim code as text: `16` bytes with its NUL, room for its `8` digits (`prvsly_admin_claim_code()`).
constexpr std::size_t kClaimCodeBytes = 16;
/// How often the claim code is shown again while the admin has no password: every `20.0` seconds, so somebody who looks at the screen a little later still finds it; a notification stays `3` s.
constexpr double kClaimCodeRepeatSeconds = 20.0;
/// Previous's settings, in the `root` setting's folder: `"previous.cfg"`.
constexpr const char *kConfigName = "previous.cfg";
/// What the log hears where no drive holds the disk the NeXT is set to start
/// from (`prvsly::machine::AskForStartDisk()`): `"no drive holds the disk the
/// NeXT is set to start from"`, which a test loop can wait for.
constexpr const char *kNoStartDiskLine = "no drive holds the disk the NeXT is set to start from";

/** @brief The front end's state; only the emulator's thread touches it. */
struct Front {
  /// The frame buffer, from `prvsly_picture_open()`; `nullptr` without a
  /// display.
  std::uint16_t *pixels = nullptr;
  /// Its pixels from line to line, at least `PRVSLY_NEXT_SCREEN_WIDTH` once
  /// open; `0` without a display.
  int pitch = 0;
  /// The display's refresh rate, in Hz: `PRVSLY_NEXT_DISPLAY_HZ`, `60.0`,
  /// until measured, then the last plausible measure. Frames are paced by
  /// it.
  double refresh_rate = PRVSLY_NEXT_DISPLAY_HZ;
  /// When the next frame is due.
  prvsly::FramePacer frames;
  /// When the tick last did what it does once a second, in seconds; the
  /// start of the run at first.
  double last_second = 0.0;
  /// When the NeXT's picture was last looked at for what NeXTSTEP shows
  /// (`LookAtScreen()`), in seconds; the start of the run at first.
  double screen_looked = 0.0;
  /// The NeXT's writes waiting to be pushed out to the card, and the counts
  /// of what it wrote.
  prvsly::next::FileSync sync;
  /// The seconds since the last report, from `0` to `kReportSeconds` less
  /// one; `0` at the start.
  unsigned speed_seconds = 0;
  /// When the last report was, in seconds; the start of the run at first.
  /// The profile's shares are of the time since.
  double speed_since = 0.0;
  /// The speed's counters at the last report (`prvsly::machine::ReadSpeed()`),
  /// from which the next report measures the NeXT's speed and the i860's
  /// share; those at the start of the run at first, all `0` and without a
  /// board before it.
  prvsly::machine::SpeedReading reported{};
  /// Whether the admin's address notification was shown, which happens once a
  /// run (`ShowNetworkAddress()` and `ShowAdmin()`); `false` at the start.
  bool address_shown = false;
  /// When the claim code was last shown, in seconds; `-kClaimCodeRepeatSeconds` at the start, so the first code is shown at once.
  double code_shown = -kClaimCodeRepeatSeconds;
  /// When the display last changed its mode, in seconds
  /// (`prvsly_display_match_rate()`); `0`, never, at the start. The boot
  /// screen waits for a screen to show a picture again after it.
  double mode_changed = 0.0;
  /// `previous.cfg`'s path, `kConfigName` in the `root` setting's folder;
  /// empty at the start.
  std::array<char, FILENAME_MAX> config{};
  /// The start the disk was last looked for at
  /// (`prvsly::machine::AskForStartDisk()`); none at the start.
  prvsly::machine::StartWatch starts{};
  /// The NeXT's disk work since the machine started: each read and write of
  /// a disk image as `DiskBegins()` and `DiskEnds()` tell it, and each SCSI
  /// wait Previous's model gives (`host_scsi_time_modeled()`); all `0` at
  /// the start.
  prvsly::machine::DiskTally disk{};
  /// Whether the board was asked for the second display's buffer
  /// (`OpenSecondScreen()`), which happens once a run; `false` at the start.
  bool second_asked = false;
  /// The second display's buffer, as the board gave it; `nullptr` at the
  /// start and where the board can't show a second display.
  std::uint16_t *second_pixels = nullptr;
  /// Its pixels from line to line; `0` at the start.
  int second_pitch = 0;
  /// What the buffer held at the last frame while the board showed it
  /// (`prvsly::machine::SecondStepOf()`); `std::nullopt` at the start and
  /// while it shows none.
  std::optional<prvsly::machine::SecondPicture> second_drawn{};
  /// The gaps between the frames shown (`ShowDueFrame()`); none at the
  /// start, and none across a pause of the NeXT (`ShowNextAgain()`).
  prvsly::machine::GapTally frame_gaps{};
  /// The gaps between the ticks, 5 ms of the NeXT's time apart; none at the
  /// start, and none across a pause of the NeXT.
  prvsly::machine::GapTally tick_gaps{};
};

/// The front end.
Front s_Front;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the NeXT's one front end, see above

/**
 * @brief Shows the NeXT's picture at the aspect setting:
 *        `PRVSLY_NEXT_SCREEN_ASPECT` times the `aspect` setting, `1.0` without
 *        it (`prvsly_picture_view` in `host/picture.h`).
 */
void ApplyView() {
  prvsly_picture_view(0, 0, PRVSLY_NEXT_SCREEN_WIDTH, PRVSLY_NEXT_SCREEN_HEIGHT,
                      PRVSLY_NEXT_SCREEN_ASPECT * prvsly_setting_real(PRVSLY_SETTING_ASPECT, PRVSLY_SETTING_ASPECT_DEFAULT));
}

/**
 * @brief The frame buffer, every line of it the picture takes.
 * @return It, `PRVSLY_NEXT_SCREEN_HEIGHT` lines of `pitch` pixels; empty
 *         without a display.
 */
std::span<std::uint16_t> FrameBuffer() {
  if (s_Front.pixels == nullptr) {
    return {};
  }
  const auto pitch = static_cast<std::size_t>(s_Front.pitch);
  return {s_Front.pixels, pitch * PRVSLY_NEXT_SCREEN_HEIGHT};
}

/** @brief Writes black over the picture's part of the frame buffer,
 *         `PRVSLY_NEXT_SCREEN_WIDTH` by `PRVSLY_NEXT_SCREEN_HEIGHT`; without
 *         a display nothing. */
void ClearFrameBuffer() {
  const std::span<std::uint16_t> pixels = FrameBuffer();
  const auto pitch = static_cast<std::size_t>(s_Front.pitch);
  for (std::size_t line = 0; line < PRVSLY_NEXT_SCREEN_HEIGHT && !pixels.empty(); ++line) {
    std::ranges::fill(pixels.subspan(line * pitch, PRVSLY_NEXT_SCREEN_WIDTH), std::uint16_t{0});
  }
}

/**
 * @brief The NeXT's picture in the frame buffer, as the last frame left it.
 * @return `PRVSLY_NEXT_SCREEN_WIDTH` by `PRVSLY_NEXT_SCREEN_HEIGHT` pixels,
 *         the rows `pitch` apart, with the front end's notifications where a
 *         frame drew them over it; empty without a display.
 */
prvsly::Rgb565Area NextPicture() {
  return {.pixels = FrameBuffer(),
          .pitch = static_cast<std::size_t>(s_Front.pitch),
          .width = PRVSLY_NEXT_SCREEN_WIDTH,
          .height = PRVSLY_NEXT_SCREEN_HEIGHT};
}

/**
 * @brief A generated part of NeXTSTEP's screen as an area.
 * @param pixels Its pixels, row by row from the top left.
 * @param width Its columns.
 * @param height Its rows.
 * @return The area, its rows @p width pixels apart.
 */
constexpr prvsly::Rgb565Area PartArea(std::span<const std::uint16_t> pixels, int width, int height) {
  return {.pixels = pixels, .pitch = static_cast<std::size_t>(width), .width = width, .height = height};
}

/// The parts of NeXTSTEP's screen the front end looks for, the pixels
/// `tests/pi/screens.json` names (`prvsly_screen_parts.hpp`).
constexpr prvsly::machine::ScreenParts kScreenParts{
    .workspace_title = PartArea(prvsly::next::generated::kWorkspaceTitle, prvsly::next::generated::kWorkspaceTitleWidth,
                                prvsly::next::generated::kWorkspaceTitleHeight),
    .power_panel_title = PartArea(prvsly::next::generated::kPowerPanelTitle, prvsly::next::generated::kPowerPanelTitleWidth,
                                  prvsly::next::generated::kPowerPanelTitleHeight)};

/**
 * @brief Looks at the NeXT's picture for what NeXTSTEP shows, once every
 *        `kScreenLookSeconds`, and publishes it with the NeXT's run
 *        (`prvsly::machine::NoteScreen()`).
 *
 * The tick calls it right after it has shown a frame, so the picture it
 * reads is the NeXT's display as that frame copied it. A start sets the
 * published screen back to `prvsly::next::Screen::Other` and has the display
 * copied whole with the next frame (`Screen_Reset()` in
 * `emulator/previous/screen/screen_calls.cpp`), so no look after a start
 * reads the picture from before it. A test build's profiler records the look
 * as a step (`prvsly::profiler::Mark::ScreenLook`).
 *
 * @param now The time, in seconds.
 */
void LookAtScreen(double now) {
  if (now - s_Front.screen_looked < kScreenLookSeconds) {
    return;
  }
  s_Front.screen_looked = now;
  const prvsly::profiler::Step look{prvsly::profiler::Mark::ScreenLook};
  prvsly::machine::NoteScreen(prvsly::machine::ScreenOf(NextPicture(), kScreenParts));
}

/**
 * @brief Measures the display's refresh rate over `kMeasuredRefreshes`
 *        refreshes, which a refresh missed among them doesn't change, and
 *        logs it.
 *
 * It waits for `kSkippedRefreshes` and then `kMeasuredRefreshes`
 * refreshes. A measure outside `20` to `250` Hz is not kept, and the rate
 * stays as it was. The log hears `"display refresh rate "` and the rate
 * kept, to three decimals.
 */
void MeasureRefreshRate() {
  for (int refresh = 0; refresh < kSkippedRefreshes; ++refresh) {
    prvsly_picture_show(1);
  }
  std::array<double, kMeasuredRefreshes + 1> times{};
  times.front() = prvsly_time();
  for (double &time : std::span{times}.subspan(1)) {
    prvsly_picture_show(1);
    time = prvsly_time();
  }
  const double rate = prvsly::RefreshRate(times);
  if (prvsly::PlausibleRefreshRate(rate)) {
    s_Front.refresh_rate = rate;
  }
  prvsly::TextLine line;
  line << "display refresh rate " << prvsly::Fixed{.value = s_Front.refresh_rate, .decimals = 3} << " Hz";
  prvsly_log(line.CString());
}

/**
 * @brief Asks the board for the second display's buffer and hands it to the
 *        copies of the cube's own display (`prvsly_next_cube_screen_attach()`),
 *        once a run, at the first frame.
 *
 * Where the board can't show a second picture
 * (`prvsly_picture_open_second()` answers other than `0`), nothing is asked
 * again, and nothing is drawn for one.
 */
void OpenSecondScreen() {
  if (s_Front.second_asked) {
    return;
  }
  s_Front.second_asked = true;
  std::uint16_t *pixels = nullptr;
  int pitch_bytes = 0;
  if (prvsly_picture_open_second(PRVSLY_NEXT_SCREEN_WIDTH, PRVSLY_NEXT_SCREEN_HEIGHT, &pixels, &pitch_bytes) != 0) {
    return;
  }
  s_Front.second_pixels = pixels;
  s_Front.second_pitch = pitch_bytes / kBytesPerPixel;
  prvsly_next_cube_screen_attach(pixels, s_Front.second_pitch);
}

/**
 * @brief Fills the second display's buffer while the board shows it
 *        (`prvsly_picture_second_shown()`): the cube's own display beside a
 *        NeXTdimension's picture, what changed of it or all of it where it is
 *        shown anew; the notice that the NeXT has one display on every other
 *        NeXT, drawn once (`prvsly::machine::SecondStepOf()`). Nothing while
 *        the board shows none, so a NeXT without a second display costs
 *        nothing.
 */
void ShowSecondScreen() {
  OpenSecondScreen();
  const prvsly::machine::SecondStep step =
      prvsly::machine::SecondStepOf(prvsly_picture_second_shown() != 0, s_Front.second_drawn,
                                    prvsly::machine::SecondPictureOf(prvsly_next_dimension_shown() != 0));
  if (step.copy_cube) {
    static_cast<void>(prvsly_next_cube_screen_copy(step.copy_whole ? 1 : 0));
  }
  if (step.draw_notice) {
    prvsly_front_draw_second_notice(s_Front.second_pixels, s_Front.second_pitch, PRVSLY_NEXT_SCREEN_WIDTH,
                                    PRVSLY_NEXT_SCREEN_HEIGHT);
  }
  s_Front.second_drawn = step.drawn;
}

/** @brief Forgets the last frame and tick for their gaps, after the NeXT
 *         paused, so the pause is no gap. */
void RestartGaps() {
  s_Front.frame_gaps.Restart();
  s_Front.tick_gaps.Restart();
}

/**
 * @brief Notes a frame's or a tick's time, and logs its gap where it is
 *        `prvsly::machine::kLongGapSeconds` or more:
 *        `"pause: frame gap 105 ms"`.
 * @param tally The frames' or the ticks' tally.
 * @param what `"frame"` or `"tick"`, for the log.
 * @param now The time, in seconds.
 */
void NoteGap(prvsly::machine::GapTally &tally, const char *what, double now) {
  const std::optional<double> gap = tally.Note(now);
  if (!gap || *gap < prvsly::machine::kLongGapSeconds) {
    return;
  }
  prvsly::TextLine line;
  line << "pause: " << what << " gap " << prvsly::Fixed{.value = *gap * kMillisecondsPerSecond, .decimals = 0}
       << " ms";
  prvsly_log(line.CString());
}

/**
 * @brief Adds a tally's figures to the gaps' line, where it has a gap:
 *        `" frame 17/33/105 ms 1 long"`, the median, the 99th percentile and
 *        the longest gap, and the gaps of `prvsly::machine::kLongGapSeconds`
 *        and more.
 * @param line The gaps' line.
 * @param tally The tally, which starts anew.
 * @param what `"frame"` or `"tick"`.
 */
void AddGaps(prvsly::TextLine &line, prvsly::machine::GapTally &tally, const char *what) {
  const prvsly::machine::GapFigures figures = tally.Take();
  if (figures.count == 0) {
    return;
  }
  line << ' ' << what << ' ' << figures.median_ms << '/' << figures.p99_ms << '/' << figures.longest_ms << " ms "
       << figures.long_count << " long";
}

/**
 * @brief Logs the gaps between the frames shown and between the ticks since
 *        the last report, on a line of their own after the speed's, which
 *        leaves them no room: `"gaps: frame 17/33/105 ms 1 long tick 5/7/82
 *        ms 1 long"` (`AddGaps()`). Nothing where neither has a gap.
 */
void ReportGaps() {
  prvsly::TextLine line;
  line << kGapsLead;
  AddGaps(line, s_Front.frame_gaps, "frame");
  AddGaps(line, s_Front.tick_gaps, "tick");
  if (line.View() != kGapsLead) {
    prvsly_log(line.CString());
  }
}

/** @brief Shows the NeXT's picture again after a panel of the front end took
 *         its place while the NeXT ran, as the menu or a message: its view,
 *         all of it copied anew, and a frame due from now. The pause is no
 *         gap (`RestartGaps()`). */
void ShowNextAgain() {
  ApplyView();
  prvsly_next_screen_copy(1);
  s_Front.frames.Start(prvsly_time());
  RestartGaps();
}

/** @brief Shows the NeXT's display: what changed of it, the second
 *         display's picture (`ShowSecondScreen()`), the
 *         notifications over it, and while the NeXT starts the boot screen in its place
 *         (`prvsly_front_boot_frame()`). Where the notifications were drawn,
 *         their rows are copied again next time. The copy's time and the
 *         time of the front end's own drawing are added to the frame's parts
 *         (`PRVSLY_FRAME_COPY` and `PRVSLY_FRAME_OVERLAY` in
 *         `emulator/previous/profile/profile.h`). A test build's profiler
 *         records the frame as a step (`prvsly::profiler::Mark::NextFrame`). */
void ShowFrame() {
  const prvsly::profiler::Step frame{prvsly::profiler::Mark::NextFrame};
  const double start = prvsly_time();
  prvsly_next_screen_copy(0);
  ShowSecondScreen();
  const double copied = prvsly_time();
  if (prvsly_front_draw_notification(s_Front.pixels, s_Front.pitch, PRVSLY_NEXT_SCREEN_WIDTH,
                                     PRVSLY_NEXT_SCREEN_HEIGHT) != 0) {
    const prvsly_rows covered = prvsly_front_notification_rows(PRVSLY_NEXT_SCREEN_HEIGHT);
    prvsly_next_screen_redraw_rows(covered.first, covered.count);
  }
  prvsly_front_boot_frame(s_Front.mode_changed);
  prvsly_frame_part_add(PRVSLY_FRAME_COPY, copied - start);
  prvsly_frame_part_add(PRVSLY_FRAME_OVERLAY, prvsly_time() - copied);
  prvsly_picture_show(0);
}

/**
 * @brief The address that opens the admin's web UI, once the network has an
 *        address and the admin listens.
 * @param out Where it goes.
 * @return The web address with port `8810` (`prvsly::WebAddress()`), a prefix of @p out.
 *         Empty before the network has an address, while the admin does not
 *         listen (`prvsly_admin_port()`), and where it does not fit.
 */
std::string_view AdminAddress(std::span<char> out) {
  const unsigned port = prvsly_admin_port();
  std::array<char, kAddressBytes> address{};
  if (port == kNoAdminPort || port > std::numeric_limits<std::uint16_t>::max() ||
      prvsly_network_address(address.data(), static_cast<unsigned>(address.size())) == 0) {
    return {};
  }
  return prvsly::WebAddress(address.data(), static_cast<std::uint16_t>(port), out);
}

/** @brief Shows the address of the admin's web UI once, when there is one
 *         (`AdminAddress()`), in the admin's notification. Only while the
 *         `admin` and `admin_address` settings are on, as
 *         `PRVSLY_SETTING_ADMIN_DEFAULT` and
 *         `PRVSLY_SETTING_ADMIN_ADDRESS_DEFAULT` say they are without them;
 *         once a second (`prvsly::machine::Tick`). */
void ShowNetworkAddress() {
  if (s_Front.address_shown ||
      !prvsly_setting_on(prvsly_setting_text(PRVSLY_SETTING_ADMIN, nullptr), PRVSLY_SETTING_ADMIN_DEFAULT) ||
      !prvsly_setting_on(prvsly_setting_text(PRVSLY_SETTING_ADMIN_ADDRESS, nullptr), PRVSLY_SETTING_ADMIN_ADDRESS_DEFAULT)) {
    return;
  }
  std::array<char, kWebAddressBytes> url{};
  const std::string_view shown = AdminAddress(url);
  if (shown.empty()) {
    return;
  }
  prvsly::TextLine subject;
  subject << shown;
  const prvsly_notification notification{
      .notice = PRVSLY_NOTICE_ADMIN, .drive = PRVSLY_NOTICE_NO_DRIVE, .subject = subject.CString(), .code = ""};
  prvsly_front_notify(&notification);
  s_Front.address_shown = true;
}

/**
 * @brief Shows the admin's claim code while the admin has no password, in the
 *        admin's notification: its address (`AdminAddress()`) and the code on
 *        a line of its own; again every `kClaimCodeRepeatSeconds`.
 *
 * Only somebody who sees this screen may set the admin's password
 * (`interface/admin-access/claim_code.hpp`). The admin starts only once the
 * network has its address, so a code comes with one; a code without an
 * address is not shown. The notification rewrites the address's
 * (`ShowNetworkAddress()`), as both are the admin's. Once a second
 * (`prvsly::machine::Tick`).
 *
 * @param now The time, in seconds.
 */
void ShowAdmin(double now) {
  if (!prvsly_setting_on(prvsly_setting_text(PRVSLY_SETTING_ADMIN, nullptr), PRVSLY_SETTING_ADMIN_DEFAULT)) {
    return;
  }
  std::array<char, kClaimCodeBytes> code{};
  if (prvsly_admin_claim_code(code.data(), static_cast<unsigned>(code.size())) == 0 ||
      now - s_Front.code_shown < kClaimCodeRepeatSeconds) {
    return;
  }
  std::array<char, kWebAddressBytes> url{};
  const std::string_view shown = AdminAddress(url);
  if (shown.empty()) {
    return;
  }
  prvsly::TextLine subject;
  subject << shown;
  const prvsly_notification notification{
      .notice = PRVSLY_NOTICE_ADMIN, .drive = PRVSLY_NOTICE_NO_DRIVE, .subject = subject.CString(), .code = code.data()};
  prvsly_front_notify(&notification);
  s_Front.address_shown = true;
  s_Front.code_shown = now;
}

/**
 * @brief Logs how fast the NeXT ran, how much of its clock a
 *        NeXTdimension's i860 ran, the ARM's clock and temperature, and the
 *        time that went to other things than the NeXT's CPU.
 *
 * The line is `"speed "`, the percent, `"%, ARM "`, the MHz and the degrees
 * Celsius, then each profile kind's share of the time since the last
 * report, and in brackets the share of each part of showing the frames
 * (`prvsly_frame_part`), which together are the frames' share:
 * `"(frames: copy 8% overlay 0% capture 0% tasks 2% picture 1%)"`.
 * The board counts the last three (`prvsly_picture_times()`). The profile's
 * sums start again from `0`. It ends with `"; disk "`, the writes the NeXT
 * has made to its files since the run started, the KiB they came to, and the
 * syncs that pushed them out to the card. Where the kernel's display driver
 * flipped since the last report, `"; flips "` follows with the flips one
 * refresh after the flip before, those in the same refresh, whose frame the
 * screen never showed, and those two or more refreshes later, which showed
 * the old frame again: `"; flips 598 next 0 same 1 later"`. A line of
 * their own follows with the gaps between the frames shown and between the
 * ticks (`ReportGaps()`).
 *
 * The speed is how fast the NeXT ran from the last report's reading of the
 * speed's counters to @p reading, in percent of the real machine's speed
 * (`prvsly::SharesBetween()`), the same as a client of the admin's
 * structured state works out over any span. While a NeXTdimension is
 * active, `", i860 "` and a percent stand between the NeXT's percent and
 * `", ARM "`, as in `"speed 100%, i860 21%, ARM"`: the cycles its i860 ran
 * or, while it only waited, rested in that time, as a share of what its
 * clock of `i860_cpu_device::kMegahertz` runs in it.
 *
 * @param now The time, in seconds; the profile's shares are of the time
 *        since the last report, and left out where that is `0`.
 * @param reading The speed's counters now (`prvsly::machine::ReadSpeed()`),
 *        which the next report measures from.
 */
void ReportSpeed(double now, const prvsly::machine::SpeedReading &reading) {
  const double span = now - s_Front.speed_since;
  unsigned megahertz = 0;
  unsigned celsius = 0;
  prvsly_cpu_status(&megahertz, &celsius);
  const prvsly::SpeedShares shares = prvsly::SharesBetween(s_Front.reported, reading);
  s_Front.reported = reading;
  prvsly::TextLine line;
  line << "speed " << prvsly::Percent(shares.next) << '%';
  if (shares.i860) {
    line << ", i860 " << prvsly::Percent(*shares.i860) << '%';
  }
  line << ", ARM " << megahertz << " MHz " << celsius << " C;";
  for (int kind = PRVSLY_PROFILE_FRAMES; kind < PRVSLY_PROFILE_KINDS; ++kind) {
    const auto profile = static_cast<enum prvsly_profile_kind>(kind);
    const double seconds = prvsly_profile_take(profile);
    if (span > 0.0) {
      line << ' ' << prvsly_profile_name(profile) << ' ' << prvsly::Percent(seconds / span) << '%';
    }
  }
  prvsly_show_times shown{};
  prvsly_picture_times(&shown);
  prvsly_frame_part_add(PRVSLY_FRAME_CAPTURE, shown.capture);
  prvsly_frame_part_add(PRVSLY_FRAME_TASKS, shown.tasks);
  prvsly_frame_part_add(PRVSLY_FRAME_PICTURE, shown.picture);
  prvsly::TextLine parts;
  for (int part = PRVSLY_FRAME_COPY; part < PRVSLY_FRAME_PARTS; ++part) {
    const auto frame_part = static_cast<enum prvsly_frame_part>(part);
    const double seconds = prvsly_frame_part_take(frame_part);
    if (span > 0.0) {
      parts << ' ' << prvsly_frame_part_name(frame_part) << ' ' << prvsly::Percent(seconds / span) << '%';
    }
  }
  if (span > 0.0) {
    line << " (frames:" << parts.View() << ')';
  }
  line << "; disk " << s_Front.sync.Writes() << " writes " << s_Front.sync.Bytes() / kBytesPerKib << " KiB "
       << s_Front.sync.Syncs() << " syncs";
  if (shown.flips_next != 0 || shown.flips_same != 0 || shown.flips_later != 0) {
    line << "; flips " << shown.flips_next << " next " << shown.flips_same << " same " << shown.flips_later
         << " later";
  }
  prvsly_log(line.CString());
  ReportGaps();
  s_Front.speed_since = now;
}

/** @brief Waits for a key, the menu, or a request from the admin, the
 *         display and the sound kept going. A press of any key ends it, the
 *         menu key after the menu; releases are skipped. */
void WaitForKey() {
  for (;;) {
    prvsly_next_idle();
    prvsly_picture_show(1);
    int usage = 0;
    int pressed = 0;
    while (prvsly_key_event(&usage, &pressed) != 0) {
      if (pressed == 0) {
        continue;
      }
      if (usage == PRVSLY_MENU_KEY) {
        prvsly_front_menu();
      }
      return;
    }
    if (prvsly_next_pending_requests() != 0) {
      return;
    }
  }
}

/**
 * @brief Shows why Previous stopped, for good, the display and the sound
 *        kept going.
 *
 * The front end's own panel shows it and offers to restart or switch off
 * the Pi (`prvsly_front_stopped()`); without the memory for its picture
 * nothing is shown, and the log has the reason where
 * `prvsly::machine::Stop()` gave it. A request to restart or switch off the
 * Pi is taken up (`prvsly_next_idle`).
 *
 * @param why Why.
 */
[[noreturn]] void Stopped(const char *why) {
  prvsly::machine::SetDialog(prvsly::next::Dialog::Stopped);
  static_cast<void>(prvsly_front_stopped(PRVSLY_STOP_PREVIOUS, why));
  for (;;) {
    prvsly_next_idle();
    prvsly_picture_show(1);
  }
}

/**
 * @brief A read or write of one of the NeXT's disk images begins: the tally
 *        takes its time, way and bytes for `DiskEnds()`, and a test build's
 *        profiler records the step.
 * @param mark `prvsly::profiler::Mark::FileRead` or
 *        `prvsly::profiler::Mark::FileWrite`.
 * @param access The way that goes with @p mark.
 * @param bytes The bytes it is asked for, any.
 */
void DiskBegins(prvsly::profiler::Mark mark, prvsly::machine::FileAccess access, std::uint32_t bytes) {
  prvsly::profiler::MarkBegin(mark, 0);
  s_Front.disk.FileBegins({.access = access, .bytes = bytes, .began = prvsly_time()});
}

/**
 * @brief The read or write `DiskBegins()` began has ended: the tally counts
 *        it, its time goes to the speed report's disk share
 *        (`PRVSLY_PROFILE_DISK`), and a test build's profiler ends the step.
 * @param mark The step `DiskBegins()` was given.
 */
void DiskEnds(prvsly::profiler::Mark mark) {
  prvsly_profile_add(PRVSLY_PROFILE_DISK, s_Front.disk.FileEnds(prvsly_time()));
  prvsly::profiler::MarkEnd(mark, 0);
}

/**
 * @brief The display's count of its refreshes, where it has one
 *        (`prvsly_picture_refresh_count()`); only once
 *        `prvsly_picture_ready()` answered `1`.
 * @return The count, or `std::nullopt` where the display has none.
 */
std::optional<unsigned> DisplayRefreshCount() {
  unsigned count = 0;
  if (prvsly_picture_refresh_count(&count) == 0) {
    return std::nullopt;
  }
  return count;
}

/**
 * @brief Shows the NeXT's display where the display has taken the last
 *        frame and a frame is due, then looks at the picture
 *        (`LookAtScreen()`).
 *
 * A frame is due once the display's count of its refreshes has moved since
 * the last one, so each refresh gets one frame in the display's own phase,
 * and where the display has no count, a refresh on the clock after the last
 * one (`prvsly::FramePacer`).
 *
 * The tick calls it, and so does each of the four turns between two ticks,
 * 1 ms of the NeXT's time apart (`prvsly::machine::FrameTurn()`, called by
 * `Main_EventHandler()` in `previous_run.cpp`), so a due frame waits at most
 * 1 ms of the NeXT's time for its turn rather than up to a tick's 5 ms. A frame due
 * while the display still shows the last one stays due for a later turn:
 * showing it now would wait for the display's next refresh, and once the
 * frames fall behind the display every frame would, which holds a
 * TurboColor's window drag at a third of the NeXT's speed. The frame's time
 * goes to the speed report's `frames` share (`PRVSLY_PROFILE_FRAMES`).
 *
 * @param now The time, in seconds (`prvsly_time()`).
 */
void ShowDueFrame(double now) {
  if (prvsly_picture_ready() == 0) {
    return;
  }
  const std::optional<unsigned> refresh = DisplayRefreshCount();
  if (!s_Front.frames.Due(now, refresh)) {
    return;
  }
  const double start = prvsly_time();
  ShowFrame();
  NoteGap(s_Front.frame_gaps, "frame", start);
  prvsly_profile_add(PRVSLY_PROFILE_FRAMES, prvsly_time() - start);
  s_Front.frames.Shown(now, s_Front.refresh_rate, refresh);
  LookAtScreen(now);
}

}  // namespace

namespace prvsly::machine {

bool WriteFilesOut() {
  const profiler::Step files{profiler::Mark::FileSync};
  return next::SynchronizeFiles(s_Front.sync);
}

DiskTotals ReadDiskTotals() { return s_Front.disk.Totals(); }

bool PowerPanelShown() { return ContainsPart(NextPicture(), kScreenParts.power_panel_title); }

void WaitToRestart(enum prvsly_stop stop) {
  SetDialog(stop == PRVSLY_STOP_SWITCHED_OFF ? next::Dialog::SwitchedOff : stop == PRVSLY_STOP_HALTED ? next::Dialog::Halted : next::Dialog::Stopped);
  if (prvsly_front_stopped(stop, nullptr) == 0) {
    WaitForKey();
  }
  prvsly_next_release_keys();
  HandleRequests();
  RestartGaps();
}

void AskForStartDisk() {
  for (;;) {
    NoteStartDiskCheck();
    s_Front.starts.Looked(prvsly_next_starts());
    const NextSettings settings = ReadNextSettings();
    const next::BootDevice start = At(std::span{next::kStartDevices}, settings.start_from).device;
    const std::optional<prvsly_start_disk> missing = MissingStartDisk(start, settings.drives);
    if (!missing || bQuitProgram) {
      return;
    }
    SetDialog(DialogOf(*missing));
    prvsly_log(kNoStartDiskLine);
    // Paused while it asks, as while it waits to restart, so the NeXT's time
    // doesn't run on; left as it was found, which at the first start is paused.
    const bool paused = Main_PauseEmulation(false);
    const enum prvsly_start_answer answer = prvsly_front_no_start_disk(*missing);
    if (paused) {
      Main_UnPauseEmulation();
    }
    prvsly_next_release_keys();
    HandleRequests();
    if (answer != PRVSLY_START_LOOK_AGAIN) {
      NoteStartDiskCheck();
      return;
    }
  }
}

void Tick() {
  const double now = prvsly_time();
  NoteGap(s_Front.tick_gaps, "tick", now);
  const SpeedReading speed = ReadSpeed();
  PublishSpeed(speed);
  prvsly_next_network_poll();
  prvsly_profile_add(PRVSLY_PROFILE_NETWORK, prvsly_time() - now);
  ShowDueFrame(now);
  if (prvsly_next_menu_requested() != 0 || cockpit::channel.Take() == cockpit::Action::Open) {
    prvsly_next_release_keys();
    Main_PauseEmulation(false);
    prvsly_front_menu();
    Main_UnPauseEmulation();
    ShowNextAgain();
  }
  if (s_Front.sync.Due(now)) {
    const double start = prvsly_time();
    static_cast<void>(WriteFilesOut());
    prvsly_profile_add(PRVSLY_PROFILE_FILES, prvsly_time() - start);
  }
  if (now - s_Front.last_second >= kSecond) {
    s_Front.last_second = now;
    prvsly_live_readings_tick();
    ShowNetworkAddress();
    ShowAdmin(now);
    if (++s_Front.speed_seconds >= kReportSeconds) {
      s_Front.speed_seconds = 0;
      ReportSpeed(now, speed);
    }
  }
  HandleRequests();
  // A start since the disk was last looked for, as the menu's settings, a
  // restart or a start from a disk image cause while the NeXT runs: the CPU
  // runs again only after this tick.
  if (s_Front.starts.Unlooked(prvsly_next_starts())) {
    AskForStartDisk();
    SetDialog(next::Dialog::None);
    ShowNextAgain();
  }
  PublishSettingsIfChanged();
}

void FrameTurn() { ShowDueFrame(prvsly_time()); }

}  // namespace prvsly::machine

extern "C" {

/** @brief The CPU core's call to the front end, 200 times a second of the
 *         NeXT's time (`Main_EventHandler()`): the keyboards and the mouse,
 *         a press of the power key as a request to switch off whose Power
 *         panel the person answers, and the tick. */
void GuiEvent_EventHandler() {
  prvsly_next_input_poll();
  if (prvsly_next_power_requested() != 0) {
    prvsly_next_press_power();
  }
  prvsly::machine::Tick();
}

void prvsly_next_idle() {
  const double now = prvsly_time();
  prvsly_next_sound_feed_silence();
  if (s_Front.sync.Due(now)) {
    static_cast<void>(prvsly::machine::WriteFilesOut());
  }
  // While the NeXT runs, the request waits for the next tick, which asks the
  // NeXT first; a menu closes for it (prvsly_next_pending_requests()). A
  // NeXTdimension change and a start with the admin's previous.cfg are taken
  // here too, so each reaches a Previous that stopped for good, whose machine
  // may be what stopped it.
  if ((prvsly::machine::PowerRequested() || prvsly::machine::DimensionRequested() || prvsly::machine::FileSettingsRequested()) &&
      !prvsly::machine::NextRuns()) {
    prvsly::machine::HandleRequests();
  }
  // A copy's last step changes no drive, so it is taken on every round, and the admin's copy never waits for a
  // menu to close.
  prvsly::machine::HandlePlacement();
  prvsly::machine::PublishSettingsIfChanged();
}

void host_file_write_begin(uint32_t size) {
  DiskBegins(prvsly::profiler::Mark::FileWrite, prvsly::machine::FileAccess::Write, size);
}

void host_file_write_end(void) { DiskEnds(prvsly::profiler::Mark::FileWrite); }

void host_file_read_begin(uint32_t size) {
  DiskBegins(prvsly::profiler::Mark::FileRead, prvsly::machine::FileAccess::Read, size);
}

void host_file_read_end(void) { DiskEnds(prvsly::profiler::Mark::FileRead); }

#if defined(PRVSLY_TEST_API) && PRVSLY_TEST_API
void host_scsi_write_begin(void) { prvsly::profiler::MarkBegin(prvsly::profiler::Mark::ScsiWrite, 0); }

void host_scsi_write_end(void) { prvsly::profiler::MarkEnd(prvsly::profiler::Mark::ScsiWrite, 0); }
#endif

void host_scsi_time_modeled(int64_t microseconds) { s_Front.disk.ScsiTimeModeled(microseconds); }

void host_file_written(uint32_t size) {
  s_Front.sync.Written(prvsly_time(), size);
}

double prvsly_next_refresh_rate() {
  return s_Front.refresh_rate;
}

void prvsly_next_video_settings_changed() {
  if (s_Front.pixels == nullptr) {
    return;
  }
  ApplyView();
  ClearFrameBuffer();
  prvsly_next_screen_copy(1);
  // The next frame fills the second display's buffer anew: the cube's
  // display copied whole, or the notice drawn.
  s_Front.second_drawn.reset();
}

void prvsly_next_display_mode_changed() {
  if (prvsly_display_match_rate(PRVSLY_NEXT_DISPLAY_HZ) != 0) {
    s_Front.mode_changed = prvsly_time();
    MeasureRefreshRate();
  }
  prvsly_next_sound_open();
  ApplyView();
}

void prvsly_next_main() {
  int pitch_bytes = 0;
  if (prvsly_picture_open(PRVSLY_NEXT_SCREEN_WIDTH, PRVSLY_NEXT_SCREEN_HEIGHT, &s_Front.pixels, &pitch_bytes) != 0) {
    prvsly_log("no display");
    for (;;) {
      prvsly_sleep_us(kNoDisplaySleepUs);
    }
  }
  s_Front.pitch = pitch_bytes / kBytesPerPixel;
  ClearFrameBuffer();
  prvsly_next_screen_attach(s_Front.pixels, s_Front.pitch);
  ApplyView();
  if (prvsly_display_match_rate(PRVSLY_NEXT_DISPLAY_HZ) != 0) {
    s_Front.mode_changed = prvsly_time();
  }
  MeasureRefreshRate();
  prvsly_next_sound_open();
  prvsly_next_card_path(s_Front.config.data(), static_cast<unsigned>(s_Front.config.size()), "", kConfigName);
  const double now = prvsly_time();
  s_Front.frames.Start(now);
  s_Front.last_second = now;
  s_Front.screen_looked = now;
  s_Front.speed_since = now;
  s_Front.reported = prvsly::machine::ReadSpeed();
  prvsly::cockpit::channel.Publish({.storage = prvsly::cockpit::MountedStorage()});
  Stopped(prvsly::machine::RunPrevious(s_Front.config.data()));
}

}  // extern "C"
