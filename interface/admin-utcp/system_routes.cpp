/**
 * @file system_routes.cpp
 * @brief Native HTTP endpoints for structured machine state and Previous control: see `system_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-utcp/system_routes.hpp"

#include "core/next/next_blanks.hpp"
#include "core/next/next_choices.hpp"
#include "core/next/next_images.hpp"
#include "core/settings/settings.h"
#include "emulator/previous/machine/next_machine.h"
#include "emulator/previous/machine/next_settings.hpp"
#include "emulator/previous/machine/state.hpp"
#include "host/settings.h"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-http/response_head.hpp"
#include "interface/admin-utcp/json_response.hpp"
#include "interface/admin-json/json_reader.hpp"
#include "third_party/previous/src/dimension/dimension.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace prvsly::admin {

namespace {

/// The structured state route.
constexpr std::string_view kStatePath = "/api/test/system-state";
/// The recovery route.
constexpr std::string_view kStartPath = "/api/test/start-from-disk";
/// The drive-change route.
constexpr std::string_view kDrivePath = "/api/test/drive";
/// The immediate NeXT restart route.
constexpr std::string_view kRestartPath = "/api/test/restart-next";
/// The immediate NeXT switch-off route.
constexpr std::string_view kSwitchOffPath = "/api/test/switch-off-next";
/// The optical or floppy drive connection route.
constexpr std::string_view kConnectionPath = "/api/test/drive-connection";
/// The drive eject route.
constexpr std::string_view kEjectPath = "/api/test/drive-eject";
/// The blank floppy creation route.
constexpr std::string_view kBlankFloppyPath = "/api/test/blank-floppy";
/// The NeXTdimension settings route.
constexpr std::string_view kDimensionPath = "/api/test/dimension";
/// The failure reason with `utcp=0`.
constexpr std::string_view kReasonUtcpUnavailable = "utcp.unavailable";
/// The recovery image used by `start_from_disk`.
constexpr auto kRecoveryImage = std::to_array("/disks/nextstep-3.3.img");
/// The only folder from which a drive change accepts an image.
constexpr std::string_view kDiskFolder = "/disks/";
/// The largest drive-kind name the route reads.
constexpr std::size_t kDeviceNameBytesMax = 16;
/// The bytes in a blank floppy size string, including room for all seven digits.
constexpr std::size_t kFloppySizeTextBytesMax = 8;
/// The failure reason when an earlier Previous request is still pending.
constexpr std::string_view kReasonPreviousBusy = "previous_busy";
/// The failure reason when Previous cannot take a request.
constexpr std::string_view kReasonPreviousNotReady = "previous_not_ready";
/// The failure reason when the NeXT is already off.
constexpr std::string_view kReasonNextNotRunning = "next_not_running";

/**
 * @brief Reads a bounded JSON string.
 *
 * @param value The value, or none when absent.
 *
 * @param room The character buffer.
 * @return The string, or none for another type or excess length.
 */
std::optional<std::string> TextOf(const std::optional<json::Value> &value, std::span<char> room) {
  if (!value) {
    return std::nullopt;
  }
  const std::optional<std::size_t> length = value->Text(room);
  return length ? std::optional<std::string>(std::string(room.data(), *length)) : std::nullopt;
}

/**
 * @brief Writes an action result.
 *
 * @param body The destination.
 *
 * @param accepted Whether the request was queued.
 *
 * @param reason Why it was not queued, empty when accepted.
 */
void WriteAction(json::Writer &body, bool accepted, std::string_view reason) {
  body.BeginObject();
  body.Key("accepted");
  body.Bool(accepted);
  if (!accepted) {
    body.Key("reason");
    body.String(reason);
  }
  body.EndObject();
}

/**
 * @brief Sends an action result.
 *
 * @param answer The answer.
 *
 * @param bodies The available bodies.
 *
 * @param accepted Whether the request was queued.
 *
 * @param reason Why it was not queued, empty when accepted.
 */
void ActionResult(Answer &answer, JsonBodies &bodies, bool accepted, std::string_view reason = {}) {
  SendJson(answer, bodies, [accepted, reason](json::Writer &body) { WriteAction(body, accepted, reason); });
}

/**
 * @brief Whether an action may be queued to Previous.
 *
 * @param emulator Previous.
 * @return Empty when available, otherwise the refusal reason.
 */
std::string_view PreviousUnavailable(EmulatorSource &emulator) {
  if (prvsly_next_pending_requests() != 0) {
    return kReasonPreviousBusy;
  }
  return emulator.Ready() ? std::string_view{} : kReasonPreviousNotReady;
}

/**
 * @brief Whether a path character is an ASCII letter or digit.
 *
 * @param character The character.
 * @return Whether it is.
 */
bool AsciiLetterOrDigit(char character) {
  return (character >= 'A' && character <= 'Z') || (character >= 'a' && character <= 'z') || (character >= '0' && character <= '9');
}

/**
 * @brief Whether a drive path has the constrained form.
 *
 * @param path The path.
 * @return Whether it is empty or names an image directly below `/disks/`.
 */
bool ValidDrivePath(std::string_view path) {
  if (path.empty()) {
    return true;
  }
  if (!path.starts_with(kDiskFolder)) {
    return false;
  }
  const std::string_view name = path.substr(kDiskFolder.size());
  if (name.empty()) {
    return false;
  }
  for (const char character : name) {
    if (!AsciiLetterOrDigit(character) && character != '.' && character != '_' && character != '-') {
      return false;
    }
  }
  return true;
}

/**
 * @brief A validated drive-change request.
 */
struct DriveInput {
  unsigned slot = 0;                                        ///< The SCSI target.
  next::ScsiDevice device = next::ScsiDevice::None;         ///< The device kind.
  std::string path;                                         ///< The image path, empty for none.
  int write_protected = PRVSLY_DRIVE_KEEP_PROTECTION;       ///< The requested protection or the existing one.
};

/**
 * @brief Maps a drive kind to the C request's value.
 *
 * @param device The kind.
 * @return The `PRVSLY_DRIVE_*` value.
 */
int RequestDevice(next::ScsiDevice device) {
  switch (device) {
    case next::ScsiDevice::None:
      return PRVSLY_DRIVE_NONE;
    case next::ScsiDevice::HardDisk:
      return PRVSLY_DRIVE_HARD_DISK;
    case next::ScsiDevice::CdRom:
      return PRVSLY_DRIVE_CD_ROM;
    case next::ScsiDevice::Floppy:
      break;
  }
  return PRVSLY_DRIVE_NONE;
}

/**
 * @brief Parses and validates a drive-change body.
 *
 * @param arguments The argument object.
 * @return The input, or none when invalid.
 */
std::optional<DriveInput> ParseDrive(const json::Value &arguments) {
  constexpr std::array<std::string_view, 4> allowed{"slot", "device", "path", "write_protected"};
  if (arguments.GetKind() != json::Kind::kObject || !arguments.OnlyMembers(allowed)) {
    return std::nullopt;
  }
  const std::optional<json::Value> slot_value = arguments.Member("slot");
  const std::optional<std::int64_t> slot = slot_value ? slot_value->Integer() : std::nullopt;
  std::array<char, kDeviceNameBytesMax> device_text{};
  const std::optional<std::string> device = TextOf(arguments.Member("device"), device_text);
  std::array<char, next::kCardPathBytes> path_text{};
  const std::optional<std::string> path = TextOf(arguments.Member("path"), path_text);
  if (!slot || *slot < 0 || *slot >= static_cast<std::int64_t>(next::kScsiTargets) || !device || !path || !ValidDrivePath(*path)) {
    return std::nullopt;
  }
  DriveInput input;
  input.slot = static_cast<unsigned>(*slot);
  input.path = *path;
  if (*device == "none") {
    input.device = next::ScsiDevice::None;
  } else if (*device == "hard_disk") {
    input.device = next::ScsiDevice::HardDisk;
  } else if (*device == "cd_rom") {
    input.device = next::ScsiDevice::CdRom;
  } else {
    return std::nullopt;
  }
  if (input.device == next::ScsiDevice::None) {
    if (!input.path.empty()) {
      return std::nullopt;
    }
  } else {
    next::ImagePath image;
    if (!image.Set(input.path)) {
      return std::nullopt;
    }
    const std::optional<next::ImageKind> image_kind = next::ImageKindOf(image.FileName());
    if (!image_kind || next::ScsiDeviceFor(*image_kind) != input.device) {
      return std::nullopt;
    }
  }
  if (const std::optional<json::Value> protection = arguments.Member("write_protected")) {
    if (protection->GetKind() != json::Kind::kTrue && protection->GetKind() != json::Kind::kFalse) {
      return std::nullopt;
    }
    input.write_protected = protection->GetKind() == json::Kind::kTrue ? 1 : 0;
  }
  return input;
}

/** @brief A validated optical or floppy connection change. */
struct ConnectionRequest {
  unsigned slot = static_cast<unsigned>(next::kFirstOpticalDrive);  ///< The drive, from `7` to `9`.
  int connected = 0;  ///< Whether the drive is connected.
};

/** @brief A validated drive eject. */
struct EjectRequest {
  unsigned slot = 0;  ///< The drive, from `0` to `9`.
};

/**
 * @brief Parses and validates a drive-connection request body.
 *
 * @param arguments The argument object.
 * @return The drive and requested connection, or none when invalid.
 */
std::optional<ConnectionRequest> ParseConnection(const json::Value &arguments) {
  constexpr std::array<std::string_view, 2> allowed{"slot", "connected"};
  if (arguments.GetKind() != json::Kind::kObject || !arguments.OnlyMembers(allowed)) {
    return std::nullopt;
  }
  const std::optional<json::Value> slot = arguments.Member("slot");
  const std::optional<json::Value> connected = arguments.Member("connected");
  if (!slot || !connected) {
    return std::nullopt;
  }
  const std::optional<std::int64_t> number = slot->Integer();
  const bool valid = connected->GetKind() == json::Kind::kTrue || connected->GetKind() == json::Kind::kFalse;
  if (!number || !valid || *number < static_cast<std::int64_t>(next::kFirstOpticalDrive) || *number >= static_cast<std::int64_t>(next::kDrives)) {
    return std::nullopt;
  }
  return ConnectionRequest{.slot = static_cast<unsigned>(*number), .connected = connected->GetKind() == json::Kind::kTrue ? 1 : 0};
}

/**
 * @brief Parses and validates a drive-eject request body.
 *
 * @param arguments The argument object.
 * @return The drive to eject, or none when invalid.
 */
std::optional<EjectRequest> ParseEject(const json::Value &arguments) {
  constexpr std::array<std::string_view, 1> allowed{"slot"};
  if (arguments.GetKind() != json::Kind::kObject || !arguments.OnlyMembers(allowed)) {
    return std::nullopt;
  }
  const std::optional<json::Value> slot = arguments.Member("slot");
  if (!slot) {
    return std::nullopt;
  }
  const std::optional<std::int64_t> number = slot->Integer();
  return number && *number >= 0 && *number < static_cast<std::int64_t>(next::kDrives) ? std::optional(EjectRequest{.slot = static_cast<unsigned>(*number)}) : std::nullopt;
}

/** @brief A validated NeXTdimension change. */
struct DimensionRequest {
  bool enabled = false;                                      ///< Whether a cube holds the board.
  std::optional<std::size_t> memory;                         ///< Its memory choice, 4, 16, 32 or 64 MB.
  next::ImagePath rom;                                       ///< Its optional ROM path.
};

/**
 * @brief Parses and validates a NeXTdimension request body.
 *
 * @param arguments The argument object.
 * @return The change, or none when invalid.
 */
std::optional<DimensionRequest> ParseDimension(const json::Value &arguments) {
  constexpr std::array<std::string_view, 3> allowed{"enabled", "memory_mb", "rom"};
  if (arguments.GetKind() != json::Kind::kObject || !arguments.OnlyMembers(allowed)) {
    return std::nullopt;
  }
  const std::optional<json::Value> enabled = arguments.Member("enabled");
  if (!enabled || (enabled->GetKind() != json::Kind::kTrue && enabled->GetKind() != json::Kind::kFalse)) {
    return std::nullopt;
  }
  DimensionRequest request{.enabled = enabled->GetKind() == json::Kind::kTrue, .memory = std::nullopt, .rom = {}};
  if (const std::optional<json::Value> memory = arguments.Member("memory_mb")) {
    const std::optional<std::int64_t> megabytes = memory->Integer();
    if (!megabytes) {
      return std::nullopt;
    }
    constexpr std::array<std::int64_t, 4> choices{4, 16, 32, 64};
    const auto found = std::ranges::find(choices, *megabytes);
    if (found == choices.end()) {
      return std::nullopt;
    }
    request.memory = static_cast<std::size_t>(found - choices.begin());
  }
  if (const std::optional<json::Value> rom = arguments.Member("rom")) {
    std::array<char, next::kCardPathBytes> path{};
    const std::optional<std::string> text = TextOf(rom, path);
    if (!text || text->empty() || !request.rom.Set(*text)) {
      return std::nullopt;
    }
  }
  return request;
}

/** @brief A validated blank floppy creation. */
struct BlankFloppyRequest {
  unsigned bytes = 0;       ///< The image size, one of `next::kFloppyBlanks`.
  int write_protected = 0;  ///< Whether the inserted image is write protected.
};

/**
 * @brief Parses and validates a blank-floppy request body.
 *
 * @param arguments The argument object.
 * @return The image size and protection, or none when invalid.
 */
std::optional<BlankFloppyRequest> ParseBlankFloppy(const json::Value &arguments) {
  constexpr std::array<std::string_view, 2> allowed{"bytes", "write_protected"};
  if (arguments.GetKind() != json::Kind::kObject || !arguments.OnlyMembers(allowed)) {
    return std::nullopt;
  }
  std::array<char, kFloppySizeTextBytesMax> bytes_text{};
  const std::optional<std::string> bytes = TextOf(arguments.Member("bytes"), bytes_text);
  if (!bytes) {
    return std::nullopt;
  }
  BlankFloppyRequest request;
  bool known = false;
  for (const next::BlankDisk &blank : next::kFloppyBlanks) {
    if (*bytes == std::to_string(blank.bytes)) {
      request.bytes = static_cast<unsigned>(blank.bytes);
      known = true;
    }
  }
  if (!known) {
    return std::nullopt;
  }
  if (const std::optional<json::Value> protection = arguments.Member("write_protected")) {
    if (protection->GetKind() != json::Kind::kTrue && protection->GetKind() != json::Kind::kFalse) {
      return std::nullopt;
    }
    request.write_protected = protection->GetKind() == json::Kind::kTrue ? 1 : 0;
  }
  return request;
}

/**
 * @brief One consistent snapshot for a state response.
 */
struct SystemState {
  std::string_view hostname{};               ///< The current network name; empty when the kernel has none.
  std::string_view version{};                ///< The admin version; empty when unknown.
  MachineFacts facts{};                      ///< The kernel build and uptime; empty and `0` by default.
  bool running = false;                      ///< Whether the emulated NeXT runs.
  bool ready = false;                        ///< Whether Previous can switch the NeXT on.
  std::uint32_t starts = 0;                  ///< The cold-reset count.
  std::optional<std::uint32_t> uptime;       ///< The NeXT's running seconds, or none while off.
  bool pending = false;                      ///< Whether a Previous request is pending.
  machine::Dialog dialog = machine::Dialog::Stopped;  ///< The current emulator dialog.
  machine::NextSettings settings;            ///< The next start's settings.
  int mode = 0;                              ///< Previous's screen mode.
  int single_mode_slot = 0;                  ///< The monitor the host displays.
  int console_slot = 0;                      ///< The monitor NeXTSTEP uses as console.
  bool dimension_configured = false;         ///< Whether a NeXTdimension is configured.
  bool dimension_present = false;            ///< Whether that board's VRAM exists.
  bool dimension_video_enabled = false;      ///< Whether that VRAM may be displayed.
  /// The latest reading of the counters the NeXT's speed is measured by
  /// (`machine::LatestSpeed()`); none, the default, before the emulator's
  /// first tick.
  std::optional<machine::SpeedReading> speed;
  /// Whether the F12 menu shows (`machine::MenuShown()`); `false` by default.
  bool menu = false;
};

/**
 * @brief Captures the current machine and emulator state.
 *
 * @param platform The kernel.
 *
 * @param emulator Previous.
 * @return The snapshot.
 */
SystemState ReadState(Platform &platform, EmulatorSource &emulator) {
  SystemState state;
  state.hostname = platform.Hostname();
  state.version = platform.Version();
  state.facts = platform.Facts();
  state.running = emulator.Running();
  state.ready = emulator.Ready();
  state.starts = emulator.Starts();
  state.uptime = emulator.UptimeSeconds();
  state.pending = prvsly_next_pending_requests() != 0;
  state.dialog = machine::CurrentDialog();
  state.settings = machine::ReadNextSettings();
  state.mode = ConfigureParams.Screen.nMode;
  state.single_mode_slot = ConfigureParams.Screen.nSingleModeSlot;
  state.console_slot = ConfigureParams.Dimension.nConsoleSlot;
  state.dimension_configured = state.settings.dimension;
  state.dimension_present = state.console_slot > 0 && nd_vram_for_slot(state.console_slot) != nullptr;
  state.dimension_video_enabled = state.dimension_present && nd_video_enabled(state.console_slot);
  state.speed = machine::LatestSpeed();
  state.menu = machine::MenuShown();
  return state;
}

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
 * @brief Writes a reading of the speed's counters, or `null` without one.
 *
 * The object is `{"uptime_microseconds":T,"m68k":{"cycles":N,"megahertz":M},
 * "i860":{"cycles":N,"megahertz":M}}`, with `"i860":null` while no
 * NeXTdimension is active. Between two of them a client works out the NeXT's
 * speed and the i860's share as the log's speed line does
 * (`SharesBetween()` in `emulator/previous/machine/machine_rules.hpp`).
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
  body.EndObject();
}

/**
 * @brief Writes the captured state as one direct JSON object.
 *
 * @param body The destination.
 *
 * @param state The snapshot.
 */
void WriteState(json::Writer &body, const SystemState &state) {
  body.BeginObject();
  body.Key("kernel");
  body.BeginObject();
  body.Key("hostname");
  body.String(state.hostname);
  body.Key("version");
  body.String(state.version);
  body.Key("model");
  body.String(state.facts.model);
  body.Key("commit");
  body.String(state.facts.commit);
  body.Key("uptime_seconds");
  body.Integer(state.facts.uptime_seconds);
  body.Key("test_build");
  body.Bool(state.facts.test_build);
  body.Key("boot");
  TextOrNull(body, state.facts.boot);
  body.EndObject();
  body.Key("previous");
  body.BeginObject();
  body.Key("running");
  body.Bool(state.running);
  body.Key("ready");
  body.Bool(state.ready);
  body.Key("starts");
  body.Integer(state.starts);
  body.Key("uptime_seconds");
  if (state.uptime) {
    body.Integer(*state.uptime);
  } else {
    body.Null();
  }
  body.Key("pending_requests");
  body.Bool(state.pending);
  body.Key("dialog");
  body.String(machine::DialogName(state.dialog));
  body.EndObject();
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
  body.Key("menu");
  body.Bool(state.menu);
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

/**
 * @brief Handles the structured state.
 *
 * @param request The request.
 *
 * @param answer The answer.
 *
 * @param platform The kernel.
 *
 * @param emulator Previous.
 *
 * @param bodies The response bodies.
 */
void GetSystemState(const Request &request, Answer &answer, Platform &platform, EmulatorSource &emulator, JsonBodies &bodies) {
  if (!NoInput(request)) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  const SystemState state = ReadState(platform, emulator);
  SendJson(answer, bodies, [&state](json::Writer &body) { WriteState(body, state); });
}

/**
 * @brief Handles a drive change.
 *
 * @param request The request and JSON body.
 *
 * @param answer The answer.
 *
 * @param emulator Previous.
 *
 * @param bodies The response bodies.
 */
void SetDrive(const Request &request, Answer &answer, EmulatorSource &emulator, JsonBodies &bodies) {
  if (!request.head->query.empty()) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  json::Document document;
  if (!document.Parse(request.body)) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  const std::optional<DriveInput> drive = ParseDrive(document.Root());
  if (!drive) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  const std::string_view unavailable = PreviousUnavailable(emulator);
  if (!unavailable.empty()) {
    ActionResult(answer, bodies, false, unavailable);
    return;
  }
  const bool accepted = prvsly_next_request_drive(drive->slot, RequestDevice(drive->device), drive->path.c_str(), drive->write_protected) != 0;
  ActionResult(answer, bodies, accepted, accepted ? std::string_view{} : kReasonPreviousBusy);
}

/**
 * @brief Handles an optical or floppy connection change.
 *
 * @param request The request and JSON body.
 *
 * @param answer The answer.
 *
 * @param emulator Previous.
 *
 * @param bodies The response bodies.
 */
void SetDriveConnection(const Request &request, Answer &answer, EmulatorSource &emulator, JsonBodies &bodies) {
  if (!request.head->query.empty()) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  json::Document document;
  if (!document.Parse(request.body)) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  const std::optional<ConnectionRequest> connection = ParseConnection(document.Root());
  if (!connection) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  const std::string_view unavailable = PreviousUnavailable(emulator);
  if (!unavailable.empty()) {
    ActionResult(answer, bodies, false, unavailable);
    return;
  }
  const bool accepted = prvsly_next_request_drive_connection(connection->slot, connection->connected) != 0;
  ActionResult(answer, bodies, accepted, accepted ? std::string_view{} : kReasonPreviousBusy);
}

/**
 * @brief Handles a drive eject.
 *
 * @param request The request and JSON body.
 *
 * @param answer The answer.
 *
 * @param emulator Previous.
 *
 * @param bodies The response bodies.
 */
void EjectDrive(const Request &request, Answer &answer, EmulatorSource &emulator, JsonBodies &bodies) {
  if (!request.head->query.empty()) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  json::Document document;
  if (!document.Parse(request.body)) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  const std::optional<EjectRequest> eject = ParseEject(document.Root());
  if (!eject) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  const std::string_view unavailable = PreviousUnavailable(emulator);
  if (!unavailable.empty()) {
    ActionResult(answer, bodies, false, unavailable);
    return;
  }
  const bool accepted = prvsly_next_request_eject(eject->slot) != 0;
  ActionResult(answer, bodies, accepted, accepted ? std::string_view{} : kReasonPreviousBusy);
}

/**
 * @brief Handles blank floppy creation.
 *
 * @param request The request and JSON body.
 *
 * @param answer The answer.
 *
 * @param emulator Previous.
 *
 * @param bodies The response bodies.
 */
void MakeBlankFloppy(const Request &request, Answer &answer, EmulatorSource &emulator, JsonBodies &bodies) {
  if (!request.head->query.empty()) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  json::Document document;
  if (!document.Parse(request.body)) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  const std::optional<BlankFloppyRequest> blank = ParseBlankFloppy(document.Root());
  if (!blank) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  const std::string_view unavailable = PreviousUnavailable(emulator);
  if (!unavailable.empty()) {
    ActionResult(answer, bodies, false, unavailable);
    return;
  }
  const bool accepted = prvsly_next_request_blank_floppy(blank->bytes, blank->write_protected) != 0;
  ActionResult(answer, bodies, accepted, accepted ? std::string_view{} : kReasonPreviousBusy);
}

/**
 * @brief Handles a NeXTdimension change through the F12 settings path.
 *
 * @param request The request and JSON body.
 * @param answer The answer.
 * @param emulator Previous.
 * @param bodies The response bodies.
 */
void SetDimension(const Request &request, Answer &answer, EmulatorSource &emulator, JsonBodies &bodies) {
  if (!request.head->query.empty()) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  json::Document document;
  if (!document.Parse(request.body)) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  const std::optional<DimensionRequest> change = ParseDimension(document.Root());
  if (!change) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  if (prvsly_next_pending_requests() != 0) {
    ActionResult(answer, bodies, false, kReasonPreviousBusy);
    return;
  }
  const machine::NextSettings shown = machine::ReadNextSettings();
  machine::NextSettings chosen = shown;
  chosen.dimension = change->enabled;
  if (change->memory) {
    chosen.dimension_memory = change->memory;
  }
  chosen.dimension_rom = change->rom;
  // DlgMissing_Rom disables the board only in memory. Write the requested state
  // even then, because previous.cfg still enables it and the next start needs it.
  machine::NextSettings requested = shown;
  requested.dimension = !change->enabled;
  machine::CloseWithSettings(chosen, requested,
                             emulator.Running() ? machine::AfterSettings::RestartNext : machine::AfterSettings::RestartPi);
  ActionResult(answer, bodies, true);
}

/**
 * @brief Handles one Previous action with no input.
 *
 * @param request The request.
 *
 * @param answer The answer.
 *
 * @param emulator Previous.
 *
 * @param bodies The response bodies.
 *
 * @param start Whether this is start-from-disk rather than restart.
 */
void RestartNext(const Request &request, Answer &answer, EmulatorSource &emulator, JsonBodies &bodies, bool start) {
  if (!NoInput(request)) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  const std::string_view unavailable = PreviousUnavailable(emulator);
  if (!unavailable.empty()) {
    ActionResult(answer, bodies, false, unavailable);
    return;
  }
  if (start) {
    prvsly_next_request_start_from(kRecoveryImage.data());
  } else {
    prvsly_next_request_restart();
  }
  ActionResult(answer, bodies, true);
}

/**
 * @brief Handles immediate NeXT switch-off with no input.
 *
 * @param request The request.
 *
 * @param answer The answer.
 *
 * @param emulator Previous.
 *
 * @param bodies The response bodies.
 */
void SwitchOffNext(const Request &request, Answer &answer, EmulatorSource &emulator, JsonBodies &bodies) {
  if (!NoInput(request)) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  if (prvsly_next_pending_requests() != 0) {
    ActionResult(answer, bodies, false, kReasonPreviousBusy);
    return;
  }
  if (!emulator.Running()) {
    ActionResult(answer, bodies, false, kReasonNextNotRunning);
    return;
  }
  prvsly_next_request_switch_off();
  ActionResult(answer, bodies, true);
}

}  // namespace

SystemRoutes::SystemRoutes(Platform &platform, EmulatorSource &emulator) : m_pPlatform(&platform), m_pEmulator(&emulator) {}

RouteAccess SystemRoutes::AccessOf(http::Method method, std::string_view path) const {
  const bool state = method == http::Method::kGet && path == kStatePath;
  const bool action = method == http::Method::kPost &&
                      (path == kStartPath || path == kDrivePath || path == kConnectionPath || path == kEjectPath || path == kBlankFloppyPath || path == kDimensionPath || path == kRestartPath ||
                       path == kSwitchOffPath);
  return state || action ? RouteAccess::kSession : RouteAccess::kNone;
}

void SystemRoutes::Handle(const Request &request, Answer &answer) {
  if (!prvsly_setting_on(prvsly_setting_text(PRVSLY_SETTING_UTCP, nullptr), PRVSLY_SETTING_UTCP_DEFAULT)) {
    answer.Refuse(http::kStatusForbidden, kReasonUtcpUnavailable);
    return;
  }
  const std::string_view path = request.head->path;
  if (path == kStatePath) {
    GetSystemState(request, answer, *m_pPlatform, *m_pEmulator, m_Bodies);
  } else if (path == kDrivePath) {
    SetDrive(request, answer, *m_pEmulator, m_Bodies);
  } else if (path == kConnectionPath) {
    SetDriveConnection(request, answer, *m_pEmulator, m_Bodies);
  } else if (path == kEjectPath) {
    EjectDrive(request, answer, *m_pEmulator, m_Bodies);
  } else if (path == kBlankFloppyPath) {
    MakeBlankFloppy(request, answer, *m_pEmulator, m_Bodies);
  } else if (path == kDimensionPath) {
    SetDimension(request, answer, *m_pEmulator, m_Bodies);
  } else if (path == kStartPath || path == kRestartPath) {
    RestartNext(request, answer, *m_pEmulator, m_Bodies, path == kStartPath);
  } else {
    SwitchOffNext(request, answer, *m_pEmulator, m_Bodies);
  }
}

}  // namespace prvsly::admin
