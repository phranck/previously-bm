/**
 * @file system_state.cpp
 * @brief One snapshot of the machine and Previous: see `system_state.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-utcp/system_state.hpp"

#include "core/next/next_choices.hpp"
#include "core/next/next_dialog.hpp"
#include "core/next/next_screen.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "emulator/previous/profile/profile.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace prvsly::admin {

namespace {

/** @brief Whether a writer writes the clocks, which change every second. */
enum class Clocks : std::uint8_t {
  kWritten,  ///< `kernel.uptime_seconds` and `previous.uptime_seconds` are written, as `GET /api/test/system-state` answers them.
  kLeftOut,  ///< Neither is written, so an event's state changes only when the NeXT's does.
};

/**
 * @brief Writes a string or `null` when empty.
 *
 * @param body The writer after a key.
 *
 * @param text The value.
 */
void TextOrNull(json::Writer &body, std::string_view text) {
  if (text.empty()) {
    body.Null();
  } else {
    body.String(text);
  }
}

/**
 * @brief The stable name of a SCSI device.
 *
 * @param device The device.
 * @return Its schema name.
 */
std::string_view DriveName(next::ScsiDevice device) {
  switch (device) {
    case next::ScsiDevice::None:
      return "none";
    case next::ScsiDevice::HardDisk:
      return "hard_disk";
    case next::ScsiDevice::CdRom:
      return "cd_rom";
    case next::ScsiDevice::Floppy:
      return "floppy";
  }
  return "unknown";
}

/**
 * @brief Writes one clock's counter as `{"cycles":N,"megahertz":M}`.
 *
 * @param body The writer after a key.
 *
 * @param cycles The cycles the clock's CPU has run or kept, which fit JSON's
 *        and the writer's 64-bit signed integers for centuries of a 33 MHz
 *        clock.
 *
 * @param megahertz The clock they are measured against, in MHz.
 */
void WriteClock(json::Writer &body, std::uint64_t cycles, int megahertz) {
  body.BeginObject();
  body.Key("cycles");
  body.Integer(static_cast<std::int64_t>(cycles));
  body.Key("megahertz");
  body.Integer(megahertz);
  body.EndObject();
}

/**
 * @brief Writes one total as a JSON integer.
 * @param body The writer, inside an object.
 * @param key The total's key.
 * @param value The total, which a 64-bit signed integer holds for centuries
 *        of microseconds and far more bytes than a disk image has.
 */
void WriteTotal(json::Writer &body, std::string_view key, std::uint64_t value) {
  body.Key(key);
  body.Integer(static_cast<std::int64_t>(value));
}

/**
 * @brief Writes the disk work since the machine started (`machine::DiskTotals`)
 *        as `{"file_reads":N,"file_read_bytes":N,"file_read_microseconds":N,
 *        "file_writes":N,"file_write_bytes":N,"file_write_microseconds":N,
 *        "scsi_transfers":N,"scsi_modeled_microseconds":N}`.
 * @param body The writer after a key.
 * @param disk The totals.
 */
void WriteDisk(json::Writer &body, const machine::DiskTotals &disk) {
  body.BeginObject();
  WriteTotal(body, "file_reads", disk.file_reads);
  WriteTotal(body, "file_read_bytes", disk.file_read_bytes);
  WriteTotal(body, "file_read_microseconds", disk.file_read_microseconds);
  WriteTotal(body, "file_writes", disk.file_writes);
  WriteTotal(body, "file_write_bytes", disk.file_write_bytes);
  WriteTotal(body, "file_write_microseconds", disk.file_write_microseconds);
  WriteTotal(body, "scsi_transfers", disk.scsi_transfers);
  WriteTotal(body, "scsi_modeled_microseconds", disk.scsi_modeled_microseconds);
  body.EndObject();
}

/**
 * @brief Writes the time the speed report counts per kind since the machine
 *        started, as an object keyed by the log's word for each kind
 *        (`prvsly_profile_name()`), each in microseconds.
 * @param body The writer after a key.
 * @param totals The totals, by `prvsly_profile_kind`.
 */
void WriteProfile(json::Writer &body, const std::array<std::uint64_t, PRVSLY_PROFILE_KINDS> &totals) {
  body.BeginObject();
  for (std::size_t kind = 0; kind < totals.size(); ++kind) {
    WriteTotal(body, prvsly_profile_name(static_cast<enum prvsly_profile_kind>(kind)), totals.at(kind));
  }
  body.EndObject();
}

/**
 * @brief Writes a reading of the speed's counters, or `null` without one.
 *
 * The object is `{"uptime_microseconds":T,"m68k":{"cycles":N,"megahertz":M},
 * "i860":{"cycles":N,"megahertz":M},"disk":{...},"profile_microseconds":{...}}`,
 * with `"i860":null` while no NeXTdimension is active, `disk` as `WriteDisk()`
 * and `profile_microseconds` as `WriteProfile()` writes them. Between two of
 * them a client works out the NeXT's speed and the i860's share as the log's
 * speed line does (`SharesBetween()` in
 * `emulator/previous/machine/machine_rules.hpp`), and the exact disk work and
 * report shares in between by subtracting the totals.
 *
 * @param body The writer after a key.
 *
 * @param speed The reading; none before the emulator's first tick.
 */
void WriteSpeed(json::Writer &body, const std::optional<machine::SpeedReading> &speed) {
  if (!speed) {
    body.Null();
    return;
  }
  body.BeginObject();
  body.Key("uptime_microseconds");
  body.Integer(static_cast<std::int64_t>(speed->uptime_microseconds));
  body.Key("m68k");
  WriteClock(body, speed->m68k_cycles, speed->m68k_megahertz);
  body.Key("i860");
  if (speed->i860_cycles) {
    WriteClock(body, *speed->i860_cycles, speed->i860_megahertz);
  } else {
    body.Null();
  }
  body.Key("disk");
  WriteDisk(body, speed->disk);
  body.Key("profile_microseconds");
  WriteProfile(body, speed->profile_microseconds);
  body.EndObject();
}

/// The names of the Ethernet chip's connections, by
/// `prvsly_ethernet_reading::connection` from `0` to `3`; a number past them
/// is written `"unknown"`.
constexpr std::array<std::string_view, 4> kConnectionNames{"disconnected", "loopback", "thin_wire", "twisted_pair"};

/**
 * @brief The name of the Ethernet chip's connection.
 * @param connection Its number, `0` to `3` (`prvsly_ethernet_reading::connection`).
 * @return Its name from `kConnectionNames`, or `"unknown"` for any other number.
 */
std::string_view ConnectionName(std::uint8_t connection) {
  return connection < kConnectionNames.size() ? kConnectionNames.at(connection) : std::string_view{"unknown"};
}

/**
 * @brief Writes the NeXT's network from a speed reading, or `null` without one.
 *
 * The object is `{"slirp":{"started":B,"frames_from_next":N,"frames_to_next":N,"queued":N,"dropped":N},
 * "ethernet":{"connection":C,"receiving":B,"transmitter_status":N,"transmitter_mask":N,"transmitter_mode":N,
 * "receiver_status":N,"receiver_mask":N,"receiver_mode":N,"reset":N,"receive_buffer_bytes":N,
 * "transmit_buffer_bytes":N}}`, where `C` is a name from `kConnectionNames` and the registers are their bytes as
 * numbers (`machine::NetworkReading`).
 *
 * @param body The writer after a key.
 * @param speed The reading; none before the emulator's first tick.
 */
void WriteNetwork(json::Writer &body, const std::optional<machine::SpeedReading> &speed) {
  if (!speed) {
    body.Null();
    return;
  }
  const prvsly_network_reading &slirp = speed->network.slirp;
  const prvsly_ethernet_reading &chip = speed->network.chip;
  body.BeginObject();
  body.Key("slirp");
  body.BeginObject();
  body.Key("started");
  body.Bool(slirp.started);
  body.Key("frames_from_next");
  body.Integer(slirp.frames_from_next);
  body.Key("frames_to_next");
  body.Integer(slirp.frames_to_next);
  body.Key("queued");
  body.Integer(slirp.queued);
  body.Key("dropped");
  body.Integer(slirp.dropped);
  body.EndObject();
  body.Key("ethernet");
  body.BeginObject();
  body.Key("connection");
  body.String(ConnectionName(chip.connection));
  body.Key("receiving");
  body.Bool(chip.receiving);
  body.Key("transmitter_status");
  body.Integer(chip.transmitter_status);
  body.Key("transmitter_mask");
  body.Integer(chip.transmitter_mask);
  body.Key("transmitter_mode");
  body.Integer(chip.transmitter_mode);
  body.Key("receiver_status");
  body.Integer(chip.receiver_status);
  body.Key("receiver_mask");
  body.Integer(chip.receiver_mask);
  body.Key("receiver_mode");
  body.Integer(chip.receiver_mode);
  body.Key("reset");
  body.Integer(chip.reset);
  body.Key("receive_buffer_bytes");
  body.Integer(chip.receive_buffer_bytes);
  body.Key("transmit_buffer_bytes");
  body.Integer(chip.transmit_buffer_bytes);
  body.EndObject();
  body.EndObject();
}

/**
 * @brief Writes an HDMI port, or `null` for none.
 * @param body The writer after a key.
 * @param port The port, `0` or `1`, or `kFirmwarePort` for none.
 */
void WritePort(json::Writer &body, std::uint8_t port) {
  if (port == kFirmwarePort) {
    body.Null();
  } else {
    body.Integer(port);
  }
}

/**
 * @brief Writes where the machine sends the NeXT's picture as `{"port":P,"width":W,"height":H}`, or `null` while it
 *        sends it nowhere.
 *
 * `P` is the HDMI port the kernel's display driver sends it to, `0` or `1`, and `null` in the firmware's framebuffer,
 * whose port the firmware chooses; `W` by `H` is the mode's size. While the emulator has the cube's second display
 * open, `"second":S` follows, `S` the HDMI port it is shown on or `null` while it is shown on none.
 *
 * @param body The writer after a key.
 * @param picture The picture (`MachineFacts::picture`).
 */
void WritePicture(json::Writer &body, const ShownPicture &picture) {
  if (!picture.sent) {
    body.Null();
    return;
  }
  body.BeginObject();
  body.Key("port");
  WritePort(body, picture.port);
  body.Key("width");
  body.Integer(picture.width);
  body.Key("height");
  body.Integer(picture.height);
  if (picture.second_open) {
    body.Key("second");
    WritePort(body, picture.second_port);
  }
  body.EndObject();
}

/**
 * @brief Writes the members of the `kernel` object that tell the kernel's build and start and the displays on the
 *        machine: `commit`, `uptime_seconds` where the clocks are written, `test_build`, `boot`, `hdmi_displays`,
 *        the numbers of the HDMI ports a display is plugged into, in order, `[]` without one, and `picture`, where
 *        the NeXT's picture goes (`WritePicture()`).
 * @param body The destination, inside the `kernel` object.
 * @param facts The kernel's facts.
 * @param clocks Whether `uptime_seconds` is written.
 */
void WriteKernelMembers(json::Writer &body, const MachineFacts &facts, Clocks clocks) {
  body.Key("commit");
  body.String(facts.commit);
  if (clocks == Clocks::kWritten) {
    body.Key("uptime_seconds");
    body.Integer(facts.uptime_seconds);
  }
  body.Key("test_build");
  body.Bool(facts.test_build);
  body.Key("boot");
  TextOrNull(body, facts.boot);
  body.Key("hdmi_displays");
  body.BeginArray();
  // Each pass writes the lowest port left and clears its bit, so the ports
  // come out in ascending order.
  for (unsigned ports = facts.hdmi_displays; ports != 0; ports &= ports - 1U) {
    body.Integer(std::countr_zero(ports));
  }
  body.EndArray();
  body.Key("picture");
  WritePicture(body, facts.picture);
}

/**
 * @brief Writes the `previous` member: what Previous is doing, and last the dialog the NeXT waits in and which of the
 *        pictures a test waits for NeXTSTEP shows, each by its stable name (`next::DialogName()`, `next::ScreenName()`).
 * @param body The destination, inside the top-level object.
 * @param run The run state.
 * @param clocks Whether the NeXT's `uptime_seconds` is written.
 */
void WritePreviousMember(json::Writer &body, const RunState &run, Clocks clocks) {
  body.Key("previous");
  body.BeginObject();
  body.Key("running");
  body.Bool(run.previous.running);
  body.Key("ready");
  body.Bool(run.previous.ready);
  body.Key("starts");
  body.Integer(run.previous.starts);
  if (clocks == Clocks::kWritten) {
    body.Key("uptime_seconds");
    if (run.previous.uptime) {
      body.Integer(*run.previous.uptime);
    } else {
      body.Null();
    }
  }
  body.Key("pending_requests");
  body.Bool(run.pending);
  body.Key("dialog");
  body.String(next::DialogName(run.previous.dialog));
  body.Key("screen");
  body.String(next::ScreenName(run.previous.screen));
  body.EndObject();
}

/**
 * @brief Writes the `dimension` member: whether the active NeXTdimension's i860 is halted and the faults it has taken,
 *        or `null` without one, as `WriteRunStateWithoutClocks()` describes it.
 * @param body The destination, inside the top-level object.
 * @param board The i860, or none while no board is active.
 */
void WriteDimensionMember(json::Writer &body, const std::optional<DimensionRun> &board) {
  body.Key("dimension");
  if (!board) {
    body.Null();
    return;
  }
  body.BeginObject();
  body.Key("halted");
  body.Bool(board->halted);
  body.Key("faults");
  body.BeginObject();
  for (std::size_t index = 0; index < dimension::kI860FaultKinds; ++index) {
    body.Key(dimension::FaultName(dimension::FaultAt(index)));
    body.Integer(static_cast<std::int64_t>(board->faults.counts.at(index)));
  }
  body.EndObject();
  body.Key("last_fault");
  if (board->faults.last == dimension::I860Fault::kNone) {
    body.Null();
  } else {
    body.BeginObject();
    body.Key("kind");
    body.String(dimension::FaultName(board->faults.last));
    body.Key("address");
    body.Integer(static_cast<std::int64_t>(board->faults.last_address));
    body.EndObject();
  }
  body.EndObject();
}

/**
 * @brief Reads the run state with the i860's part taken from a speed reading, so a system state's run and counters
 *        come from one reading.
 * @param platform The kernel.
 * @param emulator Previous.
 * @param speed The latest speed reading (`machine::LatestSpeed()`); none before the emulator's first tick.
 * @return The snapshot, its clocks included.
 */
RunState ReadRun(const Platform &platform, const EmulatorSource &emulator, const std::optional<machine::SpeedReading> &speed) {
  RunState run;
  run.facts = platform.Facts();
  run.previous = emulator.Run();
  run.pending = prvsly_next_pending_requests() != 0;
  if (speed && speed->i860_cycles) {
    run.dimension = DimensionRun{.halted = speed->i860_halted, .faults = speed->i860_faults};
  }
  run.menu = machine::MenuShown();
  return run;
}

/**
 * @brief Writes the `menu` member, alike in the system state and in an event.
 * @param body The destination, inside the state's object.
 * @param shown Whether the Control Board shows (`RunState::menu`).
 */
void WriteMenuMember(json::Writer &body, bool shown) {
  body.Key("menu");
  body.Bool(shown);
}

}  // namespace

RunState ReadRunState(const Platform &platform, const EmulatorSource &emulator) { return ReadRun(platform, emulator, machine::LatestSpeed()); }

SystemState ReadSystemState(const Platform &platform, const EmulatorSource &emulator) {
  SystemState state;
  state.hostname = platform.Hostname();
  state.version = platform.Version();
  state.speed = machine::LatestSpeed();
  state.run = ReadRun(platform, emulator, state.speed);
  const machine::SettingsReading shown = machine::LatestSettings();
  state.settings = shown.next;
  state.mode = shown.mode;
  state.single_mode_slot = shown.single_mode_slot;
  state.console_slot = shown.console_slot;
  state.dimension_configured = shown.next.dimension;
  state.dimension_present = shown.dimension_present;
  state.dimension_video_enabled = shown.dimension_video_enabled;
  state.notifications = machine::NotificationsPosted();
  return state;
}

void WriteSystemState(json::Writer &body, const SystemState &state) {
  body.BeginObject();
  body.Key("kernel");
  body.BeginObject();
  body.Key("hostname");
  body.String(state.hostname);
  body.Key("version");
  body.String(state.version);
  body.Key("model");
  body.String(state.run.facts.model);
  WriteKernelMembers(body, state.run.facts, Clocks::kWritten);
  body.Key("secondary_core_scheduler_calls");
  body.Integer(state.run.facts.secondary_core_scheduler_calls);
  body.EndObject();
  WritePreviousMember(body, state.run, Clocks::kWritten);
  WriteDimensionMember(body, state.run.dimension);
  body.Key("display");
  body.BeginObject();
  body.Key("mode");
  body.Integer(state.mode);
  body.Key("single_mode_slot");
  body.Integer(state.single_mode_slot);
  body.Key("console_slot");
  body.Integer(state.console_slot);
  body.Key("dimension_configured");
  body.Bool(state.dimension_configured);
  body.Key("dimension_present");
  body.Bool(state.dimension_present);
  body.Key("dimension_video_enabled");
  body.Bool(state.dimension_video_enabled);
  body.EndObject();
  body.Key("speed");
  WriteSpeed(body, state.speed);
  body.Key("network");
  WriteNetwork(body, state.speed);
  WriteMenuMember(body, state.run.menu);
  body.Key("notifications");
  body.BeginObject();
  body.Key("admin");
  body.Integer(state.notifications.admin);
  body.Key("missing_disk");
  body.Integer(state.notifications.missing_disk);
  body.Key("previous");
  body.Integer(state.notifications.previous);
  body.EndObject();
  body.Key("start_from");
  body.BeginObject();
  body.Key("index");
  body.Integer(static_cast<std::int64_t>(state.settings.start_from));
  body.Key("device");
  if (state.settings.start_from < next::kStartDevices.size()) {
    body.String(next::kStartDevices.at(state.settings.start_from).name);
  } else {
    body.String("unknown");
  }
  body.EndObject();
  body.Key("drives");
  body.BeginArray();
  for (std::size_t index = 0; index < state.settings.drives.size(); ++index) {
    const machine::DriveSettings &drive = state.settings.drives.at(index);
    body.BeginObject();
    body.Key("slot");
    body.Integer(static_cast<std::int64_t>(index));
    body.Key("device");
    body.String(DriveName(drive.device));
    body.Key("connected");
    body.Bool(drive.connected);
    body.Key("inserted");
    body.Bool(drive.inserted);
    body.Key("path");
    body.String(drive.image.View());
    body.Key("write_protected");
    body.Bool(drive.write_protected);
    body.EndObject();
  }
  body.EndArray();
  body.EndObject();
}

void WriteRunStateWithoutClocks(json::Writer &body, const RunState &run) {
  body.BeginObject();
  body.Key("kernel");
  body.BeginObject();
  WriteKernelMembers(body, run.facts, Clocks::kLeftOut);
  body.EndObject();
  WritePreviousMember(body, run, Clocks::kLeftOut);
  WriteDimensionMember(body, run.dimension);
  WriteMenuMember(body, run.menu);
  body.EndObject();
}

}  // namespace prvsly::admin
