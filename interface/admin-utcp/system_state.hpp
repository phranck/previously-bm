/**
 * @file system_state.hpp
 * @brief One snapshot of the machine and Previous, read and written alike for `GET /api/test/system-state` and the events of `GET /api/test/events`.
 *
 * The run state is what tells a change of the NeXT's state: the kernel's build
 * and start, the HDMI ports a display is plugged into, what Previous is doing,
 * with the dialog the NeXT waits in and whether NeXTSTEP shows its Workspace
 * or its Power panel, whether a NeXTdimension's i860 is halted and which
 * faults it has taken, and whether the Control Board shows. The system state adds the machine's names, the calls the
 * scheduler took from another core, the display, the counters the NeXT's speed is measured by, the NeXT's network,
 * the notifications posted, the start device and the drives, which the route answers and an event leaves out,
 * because ten drives do not fit one event (`kEventBytesMax`), the counters change with every tick, the network with
 * every frame, and a loop that yields on another core counts with every turn. The `kernel`, `previous`, `dimension`
 * and `menu` members are written by one writer each for both, so a member reads alike in the answer and in the event.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_UTCP_SYSTEM_STATE_HPP_
#define PRVSLY_INTERFACE_ADMIN_UTCP_SYSTEM_STATE_HPP_

#include "emulator/dimension/i860_faults.hpp"
#include "emulator/previous/machine/next_settings.hpp"
#include "emulator/previous/machine/state.hpp"
#include "interface/admin-emulator/emulator_source.hpp"
#include "interface/admin-frame/platform.hpp"
#include "interface/admin-json/json_writer.hpp"

#include <optional>
#include <string_view>

namespace prvsly::admin {

/** @brief What the active NeXTdimension's i860 is doing, as far as a change of it is news: whether it is halted, and the faults it has taken. */
struct DimensionRun {
  bool halted = false;                    ///< Whether the i860 is halted (`machine::SpeedReading::i860_halted`); `false` by default.
  dimension::I860Faults faults{};         ///< The traps it has taken for a fault (`machine::SpeedReading::i860_faults`); none by default.
};

/** @brief What the kernel is and what Previous is doing: the part of the state whose change an event reports. */
struct RunState {
  MachineFacts facts{};                               ///< The kernel's model, build, uptime, start and HDMI ports with a display (`Platform::Facts()`); empty and `0` by default.
  /// What Previous is doing: whether the NeXT runs, whether it can be switched on, its starts, its running seconds,
  /// the dialog it waits in and what NeXTSTEP shows, all from one moment (`EmulatorSource::Run()`); as `EmulatorRun`
  /// has them by default.
  EmulatorRun previous{};
  bool pending = false;                               ///< Whether a request to Previous is still pending; `false` by default.
  /// The active NeXTdimension's i860, from the same speed reading as the system state's counters
  /// (`machine::LatestSpeed()`); none while no board is active, before the emulator's first tick, and by default.
  std::optional<DimensionRun> dimension;
  /// Whether the Control Board shows (`machine::MenuShown()`), so a client waits on the events for it to open or close;
  /// `false` by default.
  bool menu = false;
};

/** @brief Everything `GET /api/test/system-state` answers: the run state, the machine's names, the display, the speed's counters and the next start's settings. */
struct SystemState {
  std::string_view hostname{};               ///< The current network name; empty when the kernel has none, which is the default.
  std::string_view version{};                ///< The admin version; empty when unknown, which is the default.
  RunState run{};                            ///< The kernel's facts and what Previous is doing; as `RunState` has it by default.
  machine::NextSettings settings{};          ///< The next start's settings: the start device and every drive (`machine::LatestSettings()`); as `machine::NextSettings` has them by default.
  int mode = 0;                              ///< Previous's screen mode; `0` by default.
  int single_mode_slot = 0;                  ///< The monitor the host displays; `0` by default.
  int console_slot = 0;                      ///< The monitor NeXTSTEP uses as console; `0` by default.
  bool dimension_configured = false;         ///< Whether a NeXTdimension is configured; `false` by default.
  bool dimension_present = false;            ///< Whether that board's VRAM exists; `false` by default.
  bool dimension_video_enabled = false;      ///< Whether that VRAM may be displayed; `false` by default.
  /// The latest reading of the counters the NeXT's speed is measured by, with
  /// the NeXT's network (`machine::LatestSpeed()`); none, the default, before
  /// the emulator's first tick.
  std::optional<machine::SpeedReading> speed;
  /// How many notifications of each kind have been posted over the NeXT's picture since the machine started
  /// (`machine::NotificationsPosted()`); every count `0` by default.
  machine::NotificationCounts notifications{};
};

/**
 * @brief Reads the run state: the kernel's facts, what Previous is doing, the active NeXTdimension's i860, and whether the Control Board shows, nothing more.
 * @param platform The kernel.
 * @param emulator Previous.
 * @return The snapshot, its clocks included.
 */
[[nodiscard]] RunState ReadRunState(const Platform &platform, const EmulatorSource &emulator);

/**
 * @brief Reads the whole state: the run state, the machine's names, the display, the speed's counters, the Control Board and the next start's settings.
 * @param platform The kernel.
 * @param emulator Previous.
 * @return The snapshot.
 */
[[nodiscard]] SystemState ReadSystemState(const Platform &platform, const EmulatorSource &emulator);

/**
 * @brief Writes the whole state as the one JSON object `GET /api/test/system-state` answers, both clocks included.
 *
 * Its `kernel` object ends with `secondary_core_scheduler_calls`, the yields, sleeps and waits for a set event the
 * tasks' scheduler took from another core since the machine started (`MachineFacts::secondary_core_scheduler_calls`).
 * Anything but `0` there is a fault in the kernel, and `tests/pi/checks.py` fails on it. Its `network` member, after `speed` and from the same
 * reading, holds `slirp`, the frames between the NeXT's Ethernet chip and SLiRP since SLiRP last started, and
 * `ethernet`, the chip's connection, whether its receiver is copying a frame, its registers as numbers and its
 * buffers' bytes (`machine::NetworkReading`), so a start that stops on its network shows which side stopped; `null`
 * before the emulator's first tick. Its `notifications` member, after `menu`, is
 * `{"admin":A,"missing_disk":M,"previous":P}`, the notifications of each kind posted since the machine started
 * (`machine::NotificationCounts`), so a test tells whether the admin's address came at the start
 * (`admin_address`), also once its seconds are up.
 *
 * @param body The destination, before its top-level value.
 * @param state The snapshot.
 */
void WriteSystemState(json::Writer &body, const SystemState &state);

/**
 * @brief Writes the run state as an event carries it: the `kernel`, `previous`, `dimension` and `menu` members without the clocks.
 *
 * The object holds `kernel` with `commit`, `test_build`, `boot` and
 * `hdmi_displays`, the numbers of the HDMI ports a display is plugged into in
 * ascending order, `[]` without one, so plugging a display in or out is an
 * event, and `picture`, `{"port":P,"width":W,"height":H}` with the HDMI port
 * the kernel sends the NeXT's picture to and its mode's size, `P` `null` in
 * the firmware's framebuffer, or `null` while the picture goes nowhere, so a
 * picture that moves or changes its mode is an event, `previous` with `running`, `ready`, `starts`, `pending_requests`,
 * `dialog` and `screen`, and `dimension`, each written as `WriteSystemState()`
 * writes it. `screen` is `workspace` while NeXTSTEP shows its Workspace, `power_panel`
 * while it shows its Power panel and `other` otherwise (`next::ScreenName()`),
 * so a client waits for either on the events, without a screenshot.
 * Both `uptime_seconds` are left out, because they change every second, so two
 * states that differ only in them are written alike. `dimension` is `null`
 * while no NeXTdimension is active, and otherwise
 * `{"halted":B,"faults":{"unknown_instruction":N,"trap_instruction":N,"overflow":N,"instruction_access":N,"data_access":N,"floating_point":N},"last_fault":F}`,
 * where `F` is `null` before the first fault and `{"kind":K,"address":A}` after it, `K` one of the counts' names and
 * `A` the address the trap saved in `fir` (`dimension::I860Faults`). `menu` is
 * `true` while the Control Board shows and `false` otherwise, so opening or closing the menu is an event, and a client
 * waits for either on the events.
 *
 * @param body The destination, before its top-level value.
 * @param run The snapshot.
 */
void WriteRunStateWithoutClocks(json::Writer &body, const RunState &run);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_UTCP_SYSTEM_STATE_HPP_
