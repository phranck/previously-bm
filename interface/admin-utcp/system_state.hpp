/**
 * @file system_state.hpp
 * @brief One snapshot of the machine and Previous, read and written alike for `GET /api/test/system-state` and the events of `GET /api/test/events`.
 *
 * The run state is what tells a change of the NeXT's state: the kernel's build
 * and start, and what Previous is doing. The system state adds the machine's
 * names, the display, the counters the NeXT's speed is measured by, whether
 * the F12 menu shows, the start device and the drives, which the route answers
 * and an event leaves out, because ten drives do not fit one event
 * (`kEventBytesMax`) and the counters change with every tick. The `kernel` and `previous` members are written by one
 * writer each for both, so a member reads alike in the answer and in the
 * event.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_UTCP_SYSTEM_STATE_HPP_
#define PRVSLY_INTERFACE_ADMIN_UTCP_SYSTEM_STATE_HPP_

#include "emulator/previous/machine/next_settings.hpp"
#include "emulator/previous/machine/state.hpp"
#include "interface/admin-emulator/emulator_source.hpp"
#include "interface/admin-frame/platform.hpp"
#include "interface/admin-json/json_writer.hpp"

#include <cstdint>
#include <optional>
#include <string_view>

namespace prvsly::admin {

/** @brief What the kernel is and what Previous is doing: the part of the state whose change an event reports. */
struct RunState {
  MachineFacts facts{};                               ///< The kernel's model, build, uptime and start (`Platform::Facts()`); empty and `0` by default.
  bool running = false;                               ///< Whether the emulated NeXT runs; `false` by default.
  bool ready = false;                                 ///< Whether Previous can switch the NeXT on; `false` by default.
  std::uint32_t starts = 0;                           ///< How often the NeXT has started, from `0` up; `0` by default.
  std::optional<std::uint32_t> uptime{};              ///< The NeXT's running seconds, or none while it is off, which is the default.
  bool pending = false;                               ///< Whether a request to Previous is still pending; `false` by default.
  machine::Dialog dialog = machine::Dialog::Stopped;  ///< The dialog the NeXT waits in; `machine::Dialog::Stopped` by default.
};

/** @brief Everything `GET /api/test/system-state` answers: the run state, the machine's names, the display, the speed's counters, whether the F12 menu shows and the next start's settings. */
struct SystemState {
  std::string_view hostname{};               ///< The current network name; empty when the kernel has none, which is the default.
  std::string_view version{};                ///< The admin version; empty when unknown, which is the default.
  RunState run{};                            ///< The kernel's facts and what Previous is doing; as `RunState` has it by default.
  machine::NextSettings settings{};          ///< The next start's settings: the start device and every drive; as `machine::NextSettings` has them by default.
  int mode = 0;                              ///< Previous's screen mode; `0` by default.
  int single_mode_slot = 0;                  ///< The monitor the host displays; `0` by default.
  int console_slot = 0;                      ///< The monitor NeXTSTEP uses as console; `0` by default.
  bool dimension_configured = false;         ///< Whether a NeXTdimension is configured; `false` by default.
  bool dimension_present = false;            ///< Whether that board's VRAM exists; `false` by default.
  bool dimension_video_enabled = false;      ///< Whether that VRAM may be displayed; `false` by default.
  /// The latest reading of the counters the NeXT's speed is measured by
  /// (`machine::LatestSpeed()`); none, the default, before the emulator's
  /// first tick.
  std::optional<machine::SpeedReading> speed;
  bool menu = false;                         ///< Whether the F12 menu shows (`machine::MenuShown()`); `false` by default.
};

/**
 * @brief Reads the run state: the kernel's facts and what Previous is doing, nothing more.
 * @param platform The kernel.
 * @param emulator Previous.
 * @return The snapshot, its clocks included.
 */
[[nodiscard]] RunState ReadRunState(const Platform &platform, const EmulatorSource &emulator);

/**
 * @brief Reads the whole state: the run state, the machine's names, the display, the speed's counters, the F12 menu and the next start's settings.
 * @param platform The kernel.
 * @param emulator Previous.
 * @return The snapshot.
 */
[[nodiscard]] SystemState ReadSystemState(const Platform &platform, const EmulatorSource &emulator);

/**
 * @brief Writes the whole state as the one JSON object `GET /api/test/system-state` answers, both clocks included.
 * @param body The destination, before its top-level value.
 * @param state The snapshot.
 */
void WriteSystemState(json::Writer &body, const SystemState &state);

/**
 * @brief Writes the run state as an event carries it: the `kernel` and `previous` members without the clocks.
 *
 * The object holds `kernel` with `commit`, `test_build` and `boot`, and
 * `previous` with `running`, `ready`, `starts`, `pending_requests` and
 * `dialog`, each written as `WriteSystemState()` writes it. Both
 * `uptime_seconds` are left out, because they change every second, so two
 * states that differ only in them are written alike.
 *
 * @param body The destination, before its top-level value.
 * @param run The snapshot.
 */
void WriteRunStateWithoutClocks(json::Writer &body, const RunState &run);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_UTCP_SYSTEM_STATE_HPP_
