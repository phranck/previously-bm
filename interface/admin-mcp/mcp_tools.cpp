/**
 * @file mcp_tools.cpp
 * @brief The admin's MCP tool registry, structured state and control actions: see `mcp_tools.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-mcp/mcp_tools.hpp"

#include "core/next/next_choices.hpp"
#include "core/next/next_images.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "emulator/previous/machine/next_settings.hpp"
#include "emulator/previous/machine/state.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace prvsly::admin {

namespace {

/// The largest drive-kind name the adapter reads.
constexpr std::size_t kDeviceNameBytesMax = 16;
/// The recovery image used by `start_from_disk`.
constexpr std::string_view kRecoveryImage = "/disks/nextstep-3.3.img";
/// The only folder from which `set_drive` accepts an image.
constexpr std::string_view kDiskFolder = "/disks/";
/// The failure reason when an earlier Previous request is still pending.
constexpr std::string_view kReasonPreviousBusy = "previous_busy";
/// The failure reason when Previous cannot take a request.
constexpr std::string_view kReasonPreviousNotReady = "previous_not_ready";
/// The failure reason when the NeXT is already off.
constexpr std::string_view kReasonNextNotRunning = "next_not_running";

/** @brief Every callable tool, as one value shared by discovery and dispatch. */
enum class ToolId : std::uint8_t {
  GetSystemState,  ///< Read the current machine and emulator state.
  StartFromDisk,   ///< Start from the test recovery image.
  SetDrive,        ///< Set one SCSI target for the next start.
  RestartNext,     ///< Restart the emulated NeXT.
  SwitchOffNext,   ///< Switch the emulated NeXT off at once.
  RestartPi,       ///< Restart the Pi after NeXTSTEP shuts down.
  RestartPiAtOnce, ///< Restart the Pi without shutting NeXTSTEP down.
  PowerOffPi,      ///< Switch the Pi off after NeXTSTEP shuts down.
};

/** @brief One tool's public name and description. */
struct ToolSpec {
  ToolId id;                    ///< The value dispatch switches on.
  std::string_view name;        ///< The name in `tools/list` and `tools/call`.
  std::string_view description; ///< What the tool does and any important limitation.
};

/// Every available tool. Discovery iterates this table, and dispatch looks the call up here.
constexpr std::array<ToolSpec, 8> kTools{{
    {.id = ToolId::GetSystemState, .name = "get_system_state", .description = "Read kernel, admin and Previous state without screenshot bytes."},
    {.id = ToolId::StartFromDisk, .name = "start_from_disk", .description = "Restart the NeXT from the test recovery image through the existing request."},
    {.id = ToolId::SetDrive, .name = "set_drive", .description = "Set one SCSI target for the next NeXT start. Images must already be below /disks/."},
    {.id = ToolId::RestartNext, .name = "restart_next", .description = "Restart the emulated NeXT through the existing request without shutting NeXTSTEP down first."},
    {.id = ToolId::SwitchOffNext, .name = "switch_off_next", .description = "Switch the emulated NeXT off at once through the existing request."},
    {.id = ToolId::RestartPi, .name = "restart_pi", .description = "Restart the Pi after NeXTSTEP shuts down, once the response is sent."},
    {.id = ToolId::RestartPiAtOnce, .name = "restart_pi_at_once", .description = "Restart the Pi at once after the response, without shutting NeXTSTEP down."},
    {.id = ToolId::PowerOffPi, .name = "power_off_pi", .description = "Switch the Pi off after NeXTSTEP shuts down, once the response is sent."},
}};

/** @brief Finds a tool by its public name. @param name The name. @return Its specification, or `nullptr` when unknown. */
const ToolSpec *FindTool(std::string_view name) {
  for (const ToolSpec &tool : kTools) {
    if (tool.name == name) {
      return &tool;
    }
  }
  return nullptr;
}

/** @brief Writes a tool with no arguments. @param body The writer inside the tools array. @param tool The tool. */
void WriteEmptyTool(json::Writer &body, const ToolSpec &tool) {
  body.BeginObject();
  body.Key("name");
  body.String(tool.name);
  body.Key("description");
  body.String(tool.description);
  body.Key("inputSchema");
  body.BeginObject();
  body.Key("type");
  body.String("object");
  body.Key("additionalProperties");
  body.Bool(false);
  body.EndObject();
  body.EndObject();
}

/** @brief Writes the drive-setting tool and its complete input schema. @param body The writer inside the tools array. @param tool The drive tool. */
void WriteDriveTool(json::Writer &body, const ToolSpec &tool) {
  body.BeginObject();
  body.Key("name");
  body.String(tool.name);
  body.Key("description");
  body.String(tool.description);
  body.Key("inputSchema");
  body.BeginObject();
  body.Key("type");
  body.String("object");
  body.Key("properties");
  body.BeginObject();
  body.Key("slot");
  body.BeginObject();
  body.Key("type");
  body.String("integer");
  body.Key("minimum");
  body.Integer(0);
  body.Key("maximum");
  body.Integer(static_cast<std::int64_t>(next::kScsiTargets - 1));
  body.EndObject();
  body.Key("device");
  body.BeginObject();
  body.Key("type");
  body.String("string");
  body.Key("enum");
  body.BeginArray();
  body.String("none");
  body.String("hard_disk");
  body.String("cd_rom");
  body.EndArray();
  body.EndObject();
  body.Key("path");
  body.BeginObject();
  body.Key("type");
  body.String("string");
  body.Key("maxLength");
  body.Integer(static_cast<std::int64_t>(next::kCardPathBytes - 1));
  body.Key("pattern");
  body.String("^$|^/disks/[A-Za-z0-9._-]+$");
  body.EndObject();
  body.Key("write_protected");
  body.BeginObject();
  body.Key("type");
  body.String("boolean");
  body.EndObject();
  body.EndObject();
  body.Key("required");
  body.BeginArray();
  body.String("slot");
  body.String("device");
  body.String("path");
  body.EndArray();
  body.Key("additionalProperties");
  body.Bool(false);
  body.EndObject();
  body.EndObject();
}

/** @brief Writes every available tool from the registry. @param body The writer inside `result`. */
void WriteTools(json::Writer &body) {
  body.BeginObject();
  body.Key("tools");
  body.BeginArray();
  for (const ToolSpec &tool : kTools) {
    if (tool.id == ToolId::SetDrive) {
      WriteDriveTool(body, tool);
    } else {
      WriteEmptyTool(body, tool);
    }
  }
  body.EndArray();
  body.EndObject();
}

/** @brief One consistent snapshot for a state response. */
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
};

/** @brief Captures the current machine and emulator state. @param context The machine and emulator. @return The snapshot. */
SystemState ReadState(McpContext &context) {
  SystemState state;
  state.hostname = context.platform.Hostname();
  state.version = context.platform.Version();
  state.facts = context.platform.Facts();
  state.running = context.emulator.Running();
  state.ready = context.emulator.Ready();
  state.starts = context.emulator.Starts();
  state.uptime = context.emulator.UptimeSeconds();
  state.pending = prvsly_next_pending_requests() != 0;
  state.dialog = machine::CurrentDialog();
  state.settings = machine::ReadNextSettings();
  return state;
}

/** @brief Writes a string or `null` when empty. @param body The writer after a key. @param text The value. */
void TextOrNull(json::Writer &body, std::string_view text) {
  if (text.empty()) {
    body.Null();
  } else {
    body.String(text);
  }
}

/** @brief The stable name of a SCSI device. @param device The device. @return Its schema name. */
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

/** @brief Writes the captured state as one JSON object. @param body The destination. @param state The snapshot. */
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
 * @brief Writes a tool result with identical text and structured payloads.
 * @param answer The answer.
 * @param id The request ID.
 * @param context The response bodies and scratch.
 * @param is_error Whether the tool execution failed.
 * @param write_payload Writes the structured payload.
 * @tparam WritePayload The payload callback type.
 */
template <typename WritePayload>
void ToolResult(Answer &answer, const std::optional<json::Value> &id, McpContext &context, bool is_error, WritePayload write_payload) {
  json::Writer text(context.scratch);
  write_payload(text);
  if (text.Failed()) {
    answer.Refuse(http::kStatusServerError, kReasonServerError);
    return;
  }
  McpEnvelope(answer, id, http::kStatusOk, context, "result", [&](json::Writer &body) {
    body.BeginObject();
    body.Key("content");
    body.BeginArray();
    body.BeginObject();
    body.Key("type");
    body.String("text");
    body.Key("text");
    body.String(text.Written());
    body.EndObject();
    body.EndArray();
    body.Key("structuredContent");
    write_payload(body);
    body.Key("isError");
    body.Bool(is_error);
    body.EndObject();
  });
}

/** @brief Writes an action's payload. @param body The destination. @param accepted Whether the request was queued. @param reason Why it was not queued, empty when accepted. */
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

/** @brief Responds to an action tool. @param answer The answer. @param id The request ID. @param context The response storage. @param accepted Whether it was queued. @param reason Why it was not queued, empty when accepted. */
void ActionResult(Answer &answer, const std::optional<json::Value> &id, McpContext &context, bool accepted, std::string_view reason = {}) {
  ToolResult(answer, id, context, !accepted, [accepted, reason](json::Writer &body) { WriteAction(body, accepted, reason); });
}

/** @brief Whether an action may be queued to Previous. @param emulator Previous. @return Empty when available, otherwise the refusal reason. */
std::string_view PreviousUnavailable(EmulatorSource &emulator) {
  if (prvsly_next_pending_requests() != 0) {
    return kReasonPreviousBusy;
  }
  return emulator.Ready() ? std::string_view{} : kReasonPreviousNotReady;
}

/** @brief Whether a path character is an ASCII letter or digit. @param character The character. @return Whether it is. */
bool AsciiLetterOrDigit(char character) {
  return (character >= 'A' && character <= 'Z') || (character >= 'a' && character <= 'z') || (character >= '0' && character <= '9');
}

/** @brief Whether a drive path has the constrained form. @param path The path. @return Whether it is empty or names an image directly below `/disks/`. */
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

/** @brief A validated `set_drive` call. */
struct DriveInput {
  unsigned slot = 0;                         ///< The SCSI target.
  next::ScsiDevice device = next::ScsiDevice::None;  ///< The device kind.
  std::string path;                          ///< The image path, empty for none.
  int write_protected = PRVSLY_DRIVE_KEEP_PROTECTION;  ///< The requested protection or the existing one.
};

/** @brief Maps a drive kind to the C request's value. @param device The kind. @return The `PRVSLY_DRIVE_*` value. */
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

/** @brief Parses and validates `set_drive` arguments. @param arguments The argument object. @return The input, or none when invalid. */
std::optional<DriveInput> ParseDrive(const json::Value &arguments) {
  constexpr std::array<std::string_view, 4> allowed{"slot", "device", "path", "write_protected"};
  if (!arguments.OnlyMembers(allowed)) {
    return std::nullopt;
  }
  const std::optional<std::int64_t> slot = arguments.Member("slot") ? arguments.Member("slot")->Integer() : std::nullopt;
  std::array<char, kDeviceNameBytesMax> device_text{};
  const std::optional<std::string> device = McpTextOf(arguments.Member("device"), device_text);
  std::array<char, next::kCardPathBytes> path_text{};
  const std::optional<std::string> path = McpTextOf(arguments.Member("path"), path_text);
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

/** @brief Whether tool arguments are absent or an empty object. @param arguments The arguments. @return Whether they are empty. */
bool EmptyArguments(const std::optional<json::Value> &arguments) {
  return !arguments || (arguments->GetKind() == json::Kind::kObject && arguments->Size() == 0);
}

/** @brief Calls `get_system_state`. @param answer The answer. @param id The request ID. @param context The machine and response storage. */
void GetSystemState(Answer &answer, const std::optional<json::Value> &id, McpContext &context) {
  const SystemState state = ReadState(context);
  ToolResult(answer, id, context, false, [&state](json::Writer &body) { WriteState(body, state); });
}

/** @brief Calls `set_drive` after parsing its arguments. @param answer The answer. @param id The request ID. @param arguments The argument object. @param context The machine and response storage. */
void SetDrive(Answer &answer, const std::optional<json::Value> &id, const json::Value &arguments, McpContext &context) {
  const std::optional<DriveInput> drive = ParseDrive(arguments);
  if (!drive) {
    McpError(answer, id, kMcpInvalidParams, "Invalid set_drive arguments", http::kStatusOk, context);
    return;
  }
  const std::string_view unavailable = PreviousUnavailable(context.emulator);
  if (!unavailable.empty()) {
    ActionResult(answer, id, context, false, unavailable);
    return;
  }
  const bool accepted = prvsly_next_request_drive(drive->slot, RequestDevice(drive->device), drive->path.c_str(), drive->write_protected) != 0;
  ActionResult(answer, id, context, accepted, accepted ? std::string_view{} : kReasonPreviousBusy);
}

}  // namespace

void ListMcpTools(Answer &answer, const std::optional<json::Value> &id, McpContext &context) {
  McpEnvelope(answer, id, http::kStatusOk, context, "result", [](json::Writer &body) { WriteTools(body); });
}

void CallMcpTool(Answer &answer, const std::optional<json::Value> &id, const json::Value &params, McpContext &context) {
  constexpr std::array<std::string_view, 2> allowed{"name", "arguments"};
  std::array<char, kMcpNameBytesMax> name_text{};
  const std::optional<std::string> name = params.OnlyMembers(allowed) ? McpTextOf(params.Member("name"), name_text) : std::nullopt;
  if (!name) {
    McpError(answer, id, kMcpInvalidParams, "Invalid tools/call parameters", http::kStatusOk, context);
    return;
  }
  const ToolSpec *tool = FindTool(*name);
  if (tool == nullptr) {
    McpError(answer, id, kMcpInvalidParams, "Unknown tool", http::kStatusOk, context);
    return;
  }
  const std::optional<json::Value> arguments = params.Member("arguments");
  if (tool->id == ToolId::SetDrive) {
    if (!arguments || arguments->GetKind() != json::Kind::kObject) {
      McpError(answer, id, kMcpInvalidParams, "Invalid set_drive arguments", http::kStatusOk, context);
      return;
    }
    SetDrive(answer, id, *arguments, context);
    return;
  }
  if (!EmptyArguments(arguments)) {
    McpError(answer, id, kMcpInvalidParams, "Invalid tool arguments", http::kStatusOk, context);
    return;
  }
  switch (tool->id) {
    case ToolId::GetSystemState:
      GetSystemState(answer, id, context);
      return;
    case ToolId::StartFromDisk: {
      const std::string_view unavailable = PreviousUnavailable(context.emulator);
      if (!unavailable.empty()) {
        ActionResult(answer, id, context, false, unavailable);
        return;
      }
      prvsly_next_request_start_from(kRecoveryImage.data());
      ActionResult(answer, id, context, true);
      return;
    }
    case ToolId::RestartNext: {
      const std::string_view unavailable = PreviousUnavailable(context.emulator);
      if (!unavailable.empty()) {
        ActionResult(answer, id, context, false, unavailable);
        return;
      }
      prvsly_next_request_restart();
      ActionResult(answer, id, context, true);
      return;
    }
    case ToolId::SwitchOffNext:
      if (prvsly_next_pending_requests() != 0) {
        ActionResult(answer, id, context, false, kReasonPreviousBusy);
        return;
      }
      if (!context.emulator.Running()) {
        ActionResult(answer, id, context, false, kReasonNextNotRunning);
        return;
      }
      prvsly_next_request_switch_off();
      ActionResult(answer, id, context, true);
      return;
    case ToolId::RestartPi:
    case ToolId::RestartPiAtOnce:
    case ToolId::PowerOffPi: {
      PowerAction power = PowerAction::kRestart;
      if (tool->id == ToolId::RestartPiAtOnce) {
        power = PowerAction::kRestartAtOnce;
      } else if (tool->id == ToolId::PowerOffPi) {
        power = PowerAction::kPowerOff;
      }
      ActionResult(answer, id, context, true);
      if (answer.Source() != nullptr) {
        answer.RequestPower(power);
      }
      return;
    }
    case ToolId::SetDrive:
      break;
  }
}

}  // namespace prvsly::admin
