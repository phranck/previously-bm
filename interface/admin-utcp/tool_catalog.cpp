/**
 * @file tool_catalog.cpp
 * @brief The shared operation catalog and both discovery writers: see `tool_catalog.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-utcp/tool_catalog.hpp"

#include "interface/admin-http/server_events.hpp"
#include "interface/admin-utcp/state_stream.hpp"

#include <array>
#include <limits>
#include <string_view>

namespace prvsly::admin {

namespace {

/// The UTCP protocol version described by the manual.
constexpr std::string_view kUtcpVersion = "1.0.1";
/// The UTCP call template of an operation answered once over HTTP.
constexpr std::string_view kHttpTemplate = "http";
/// The UTCP call template of an operation that streams Server-Sent Events.
constexpr std::string_view kSseTemplate = "sse";
/// The version of this admin manual.
constexpr std::string_view kManualVersion = "1.0.0";
/// The client-side admin origin placeholder.
constexpr std::string_view kOriginPlaceholder = "${PRVSLY_ADMIN_ORIGIN}";
/// The client-side admin session placeholder.
constexpr std::string_view kSessionPlaceholder = "${PRVSLY_ADMIN_SESSION}";
/// The UTCP argument that carries a native JSON request body.
constexpr std::string_view kBodyField = "body";
/// The longest image path accepted by the native drive route.
constexpr std::size_t kImagePathLengthMax = 639;

/// The allowed values of a boolean flag in an existing query string.
constexpr std::array<std::string_view, 2> kFlagChoices{"0", "1"};
/// The only update-check value that has an effect.
constexpr std::array<std::string_view, 1> kUpdateChoices{"1"};

/// The optional update-check query argument.
constexpr std::array<InputSpec, 1> kUpdateInputs{{
    {.name = "check", .description = "Ask GitHub for the list of releases behind the answer, at most once every 20 seconds; the answer carries what was known before.", .choices = kUpdateChoices, .max_length = 1},
}};

/// The property of the choice to look for releases on its own, as `UpdateRoutes` reads it (`ChoiceIn()` in `interface/admin-update/update_choice.hpp`).
constexpr std::array<InputSpec, 1> kUpdateChoiceInputs{{
    {.name = "automatic", .description = "Whether the machine looks for a new release on its own, hourly; it never installs one on its own.", .type = SchemaType::kBoolean, .required = true},
}};

/// The optional query arguments of the releases' notes, as `UpdateRoutes` reads them (`interface/admin-update/update_routes.hpp`).
constexpr std::array<InputSpec, 3> kUpdateNotesInputs{{
    {.name = "language", .description = "The two lowercase letters of the notes' language; English for any other.", .max_length = 2, .pattern = "^[a-z]{2}$"},
    {.name = "since", .description = "1 for the notes of every release newer than the one that runs, as one document.", .choices = kUpdateChoices, .max_length = 1},
    {.name = "version", .description = "The release whose notes are read, such as 0.2.1; the newest where it names none that is known.", .max_length = 64, .pattern = "^[0-9A-Za-z.-]{1,64}$"},
}};

/// The optional draft fields of the existing settled-machine route.
constexpr std::array<InputSpec, 14> kSettledInputs{{
    {.name = "kind", .description = "The machine kind number.", .max_length = 10, .pattern = "^[0-9]{1,10}$"},
    {.name = "turbo", .description = "Whether a turbo board is present.", .choices = kFlagChoices, .max_length = 1},
    {.name = "colour", .description = "Whether a color board is present.", .choices = kFlagChoices, .max_length = 1},
    {.name = "dimensions", .description = "Comma-separated NeXTdimension memory sizes.", .max_length = 256, .pattern = "^[0-9]+(,[0-9]+)*$"},
    {.name = "mhz", .description = "The clock in megahertz.", .max_length = 10, .pattern = "^[0-9]{1,10}$"},
    {.name = "memory", .description = "The total memory in megabytes.", .max_length = 10, .pattern = "^[0-9]{1,10}$"},
    {.name = "banks", .description = "Comma-separated memory-bank sizes.", .max_length = 256, .pattern = "^[0-9]+(,[0-9]+)*$"},
    {.name = "dsp", .description = "The DSP name.", .max_length = 64, .pattern = "^[A-Za-z0-9_.+-]{1,64}$"},
    {.name = "dsp_memory", .description = "The DSP memory in kilobytes.", .max_length = 10, .pattern = "^[0-9]{1,10}$"},
    {.name = "floppy", .description = "Whether a floppy drive is present.", .choices = kFlagChoices, .max_length = 1},
    {.name = "optical", .description = "Whether an optical drive is present.", .choices = kFlagChoices, .max_length = 1},
    {.name = "ethernet", .description = "Whether Ethernet is present.", .choices = kFlagChoices, .max_length = 1},
    {.name = "socket", .description = "The Ethernet socket name.", .max_length = 64, .pattern = "^[A-Za-z0-9_.+-]{1,64}$"},
    {.name = "printer", .description = "Whether the printer port is in use.", .choices = kFlagChoices, .max_length = 1},
}};

/// A pattern keeps the nested UTCP body within the reader's JSON depth limit.
constexpr std::array<InputSpec, 2> kCockpitInputs{{
    {.name = "revision", .description = "Current revision returned by get_cockpit.", .type = SchemaType::kInteger,
     .required = true, .minimum = 1, .maximum = std::numeric_limits<unsigned>::max()},
    {.name = "action", .description = "One operation listed in actions. Confirm opens a panel. Only cancel can answer a preview.",
     .required = true, .max_length = 16,
     .pattern = "^(open|close|menu|next|previous|confirm|cancel|emmc|images|single|multiple|smaller|larger|fewer|more|preview)$"},
}};

/// The properties accepted by the native drive-change request body.
constexpr std::array<InputSpec, 4> kDriveInputs{{
    {.name = "slot", .description = "The SCSI target.", .type = SchemaType::kInteger, .required = true, .minimum = 0, .maximum = 6},
    {.name = "device", .description = "The device kind.", .required = true, .max_length = 9, .pattern = "^(none|hard_disk|cd_rom)$"},
    {.name = "path", .description = "An empty path for none, or a matching image directly below /disks/.", .required = true, .max_length = kImagePathLengthMax, .pattern = R"(^$|^/disks/[A-Za-z0-9._-]+$)"},
    {.name = "write_protected", .description = "Whether to protect the inserted image; omitted preserves it.", .type = SchemaType::kBoolean},
}};

/// The properties accepted by the optical and floppy connection request body.
constexpr std::array<InputSpec, 2> kConnectionInputs{{
    {.name = "slot", .description = "The optical or floppy drive's place in the drive list.", .type = SchemaType::kInteger, .required = true, .minimum = 7, .maximum = 9},
    {.name = "connected", .description = "Whether the drive is connected.", .type = SchemaType::kBoolean, .required = true},
}};

/// The property accepted by every drive eject request body.
constexpr std::array<InputSpec, 1> kEjectInputs{{
    {.name = "slot", .description = "The drive's place in the drive list.", .type = SchemaType::kInteger, .required = true, .minimum = 0, .maximum = 9},
}};

/// The properties accepted by the NeXTdimension settings request body.
constexpr std::array<InputSpec, 3> kDimensionInputs{{
    {.name = "enabled", .description = "Whether a cube holds a NeXTdimension.", .type = SchemaType::kBoolean, .required = true},
    {.name = "memory_mb", .description = "The board memory: 4, 16, 32 or 64 MB.", .type = SchemaType::kInteger, .minimum = 4, .maximum = 64},
    {.name = "rom", .description = "The board ROM's path on the card.", .max_length = 639, .pattern = "^/.*$"},
}};

/// The properties accepted by the blank floppy creation request body.
constexpr std::array<InputSpec, 2> kBlankFloppyInputs{{
    {.name = "bytes", .description = "The blank floppy size in bytes: 737280, 1474560 or 2949120.", .required = true, .max_length = 7, .pattern = "^(737280|1474560|2949120)$"},
    {.name = "write_protected", .description = "Whether to protect the inserted image; omitted leaves it writable.", .type = SchemaType::kBoolean},
}};

/// The optional sampling period in the query of a profile's start. `catalog_routes_test.cpp` holds its words and its length against the recorder's own range and default (`core/profiler/recording.hpp`), which this module, built into every kernel, cannot name.
constexpr std::array<InputSpec, 1> kProfileInputs{{
    {.name = "period_us", .description = "The microseconds between two samples of a core, from 100 to 100000; 1000 if omitted.", .max_length = 6, .pattern = "^[0-9]{1,6}$"},
}};

/// The required length of a card hold in the query of its request. `catalog_routes_test.cpp` holds its words and its length against the route's own range (`kCardHoldMsMin` and `kCardHoldMsMax` in `interface/admin-test/test_machine.hpp`), which this module, built into every kernel, does not include.
constexpr std::array<InputSpec, 1> kCardHoldInputs{{
    {.name = "ms", .description = "The milliseconds the emulator's core holds the card, from 1 to 2000.", .required = true, .max_length = 4, .pattern = "^[0-9]{1,4}$"},
}};

/// The required length of a log hold in the query of its request. `catalog_routes_test.cpp` holds its words and its length against the route's own range (`kLogHoldMsMin` and `kLogHoldMsMax` in `interface/admin-test/test_machine.hpp`), which this module, built into every kernel, does not include.
constexpr std::array<InputSpec, 1> kLogHoldInputs{{
    {.name = "ms", .description = "The milliseconds the log writer waits before its next piece of the log file, from 1 to 2000.", .required = true, .max_length = 4, .pattern = "^[0-9]{1,4}$"},
}};

/// The required length of an admin hold in the query of its request. `catalog_routes_test.cpp` holds its words and its length against the route's own range (`kAdminHoldMsMin` and `kAdminHoldMsMax` in `interface/admin-test/test_machine.hpp`), which this module, built into every kernel, does not include.
constexpr std::array<InputSpec, 1> kAdminHoldInputs{{
    {.name = "ms", .description = "The milliseconds the admin holds its own task before it answers, from 1 to 600000.", .required = true, .max_length = 6, .pattern = "^[0-9]{1,6}$"},
}};

/// Every approved operation of every build, with no raw screenshots or credential-bearing files; the documents list the ones the frame serves, so those of `TestRoutes` only in a test build. The one stream is the NeXT's run state; Activity Monitor's is left out.
constexpr std::array<ToolSpec, 40> kTools{{
    {.name = "get_health", .description = "Read the admin installation and configuration health.", .path = "/api/health", .access = RouteAccess::kPublic},
    {.name = "get_status", .description = "Read the machine, build, emulator and configuration status.", .path = "/api/status"},
    {.name = "get_session", .description = "Read whether the current caller has an admin session.", .path = "/api/session", .access = RouteAccess::kPublic},
    {.name = "get_update", .description = "Read the installed release, the newest published one and whether it is newer, and the progress of an install.", .path = "/api/update", .input_location = InputLocation::kQuery, .inputs = kUpdateInputs},
    {.name = "get_updates", .description = "Read whether the machine looks for a new release on its own.", .path = "/api/updates"},
    {.name = "set_updates", .description = "Choose whether the machine looks for a new release on its own, hourly, and read the choice as it now stands; an install is always asked for.", .method = http::Method::kPost, .path = "/api/updates", .input_location = InputLocation::kJsonBody, .inputs = kUpdateChoiceInputs},
    {.name = "look_for_updates", .description = "Ask GitHub for the list of releases behind the answer, at most once every 20 seconds, and read whether the machine looks on its own.", .method = http::Method::kPost, .path = "/api/updates/look"},
    {.name = "get_update_notes", .description = "Read a release's notes, or those of every newer release, and the runs of releases that share their notes.", .path = "/api/update/notes", .input_location = InputLocation::kQuery, .inputs = kUpdateNotesInputs},
    {.name = "install_update", .description = "Install the newest release: download this board's kernel, check it against the release's signed digests, and restart into it.", .method = http::Method::kPost, .path = "/api/update"},
    {.name = "get_pi", .description = "Read the Raspberry Pi sensors, memory, card, cores and sound.", .path = "/api/pi", .access = RouteAccess::kPublic},
    {.name = "get_activity", .description = "Read one Activity Monitor snapshot without opening a stream.", .path = "/api/activity", .access = RouteAccess::kPublic},
    {.name = "get_notifications", .description = "Read the host's current notifications.", .path = "/api/notifications", .access = RouteAccess::kPublic},
    {.name = "get_setup", .description = "Read the available systems and current setup job.", .path = "/api/setup"},
    {.name = "get_files", .description = "Read the File Viewer tree without file contents.", .path = "/api/files"},
    {.name = "get_settled_machine", .description = "Read the configuration and choices produced by a machine draft.", .path = "/api/machine/settled", .input_location = InputLocation::kQuery, .inputs = kSettledInputs},
    {.name = "get_log", .description = "Download the current Previously log.", .path = "/api/file/log"},
    {.name = "get_older_log", .description = "Download the previous Previously log.", .path = "/api/file/log-older"},
    {.name = "get_test_log", .description = "Download the test machine's log.", .path = "/api/test/log"},
    {.name = "get_firmware_config", .description = "Download the test machine's firmware settings, the card's config.txt, as the firmware reads them at the next start.", .path = "/api/test/firmware-config"},
    {.name = "start_profile", .description = "Start a profile of the test machine: every core records where it spends its time, in place of a stopped recording.", .method = http::Method::kPost, .path = "/api/test/profile-start", .input_location = InputLocation::kQuery, .inputs = kProfileInputs},
    {.name = "stop_profile", .description = "Stop the test machine's profile and read its period, the seconds it holds, its size in bytes and each core's bytes written and records overwritten.", .method = http::Method::kPost, .path = "/api/test/profile-stop"},
    {.name = "get_profile", .description = "Download the test machine's stopped profile: a header, then each core's records.", .path = "/api/test/profile"},
    {.name = "hold_card", .description = "Have the test machine's emulator core hold the card for a while from the NeXT's next tick on, as a long read of a disk image holds it, so a check can measure whether the network keeps answering meanwhile.", .method = http::Method::kPost, .path = "/api/test/card-hold", .input_location = InputLocation::kQuery, .inputs = kCardHoldInputs},
    {.name = "hold_log", .description = "Have the test machine's log writer wait a while before its next piece of the log file, as a slow card makes it wait, so a check can measure whether the emulator's frames go on meanwhile.", .method = http::Method::kPost, .path = "/api/test/log-hold", .input_location = InputLocation::kQuery, .inputs = kLogHoldInputs},
    {.name = "hold_admin", .description = "Have the test machine's admin hold its own task for a while before it answers, as a long request holds it, so a check can measure whether the admin takes connections again afterwards.", .method = http::Method::kPost, .path = "/api/test/admin-hold", .input_location = InputLocation::kQuery, .inputs = kAdminHoldInputs},
    {.name = "get_cockpit", .description = "Read F12 panels, focus, actions, revision and eMMC preview without entry contents.", .path = "/api/cockpit"},
    {.name = "operate_cockpit", .description = "Queue one safe F12 action. Poll get_cockpit until applied equals the submitted revision. Local input takes priority.", .method = http::Method::kPost, .path = "/api/cockpit/action", .input_location = InputLocation::kJsonBody, .inputs = kCockpitInputs},
    {.name = "get_system_state", .description = "Read structured kernel, Previous, NeXTdimension i860, display, speed counter, NeXT network, Cockpit, start-device and drive state without a screenshot. The kernel's state names the HDMI ports a display is plugged into, Previous's state names its dialog and whether NeXTSTEP shows its Workspace or its Power panel, and the network's state counts the frames between the NeXT's Ethernet chip and SLiRP and gives the chip's registers.", .path = "/api/test/system-state"},
    {.name = "watch_state", .description = "Stream the NeXT's run state, with the HDMI ports a display is plugged into, its dialog, whether NeXTSTEP shows its Workspace or its Power panel, and the NeXTdimension i860's halt and faults, as events, one at once and one whenever it changes.", .path = "/api/test/events", .event_kind = kEventState},
    {.name = "start_from_disk", .description = "Queue a start from the recovery image in the first SCSI target.", .method = http::Method::kPost, .path = "/api/test/start-from-disk"},
    {.name = "set_drive", .description = "Queue a validated SCSI drive change.", .method = http::Method::kPost, .path = "/api/test/drive", .input_location = InputLocation::kJsonBody, .inputs = kDriveInputs},
    {.name = "set_drive_connection", .description = "Connect or disconnect an optical or floppy drive.", .method = http::Method::kPost, .path = "/api/test/drive-connection", .input_location = InputLocation::kJsonBody, .inputs = kConnectionInputs},
    {.name = "eject_drive", .description = "Eject the image from any drive.", .method = http::Method::kPost, .path = "/api/test/drive-eject", .input_location = InputLocation::kJsonBody, .inputs = kEjectInputs},
    {.name = "make_blank_floppy", .description = "Create and insert a blank floppy image.", .method = http::Method::kPost, .path = "/api/test/blank-floppy", .input_location = InputLocation::kJsonBody, .inputs = kBlankFloppyInputs},
    {.name = "set_dimension", .description = "Enable or disable the NeXTdimension and optionally set its memory and ROM.", .method = http::Method::kPost, .path = "/api/test/dimension", .input_location = InputLocation::kJsonBody, .inputs = kDimensionInputs},
    {.name = "restart_next", .description = "Queue an immediate NeXT restart.", .method = http::Method::kPost, .path = "/api/test/restart-next"},
    {.name = "switch_off_next", .description = "Queue an immediate NeXT switch-off.", .method = http::Method::kPost, .path = "/api/test/switch-off-next"},
    {.name = "restart_pi", .description = "Restart the Pi after NeXTSTEP shuts down.", .method = http::Method::kPost, .path = "/api/reboot"},
    {.name = "restart_pi_at_once", .description = "Restart the Pi immediately without asking NeXTSTEP to shut down.", .method = http::Method::kPost, .path = "/api/pi/reboot"},
    {.name = "power_off_pi", .description = "Shut down NeXTSTEP and then switch off the Pi.", .method = http::Method::kPost, .path = "/api/pi/poweroff"},
}};

/**
 * @brief Writes one property schema.
 * @param body The destination.
 * @param input The argument definition.
 */
void WritePropertySchema(json::Writer &body, const InputSpec &input) {
  body.BeginObject();
  body.Key("description");
  body.String(input.description);
  body.Key("type");
  switch (input.type) {
    case SchemaType::kString:
      body.String("string");
      break;
    case SchemaType::kInteger:
      body.String("integer");
      break;
    case SchemaType::kBoolean:
      body.String("boolean");
      break;
  }
  if (!input.choices.empty()) {
    body.Key("enum");
    body.BeginArray();
    for (const std::string_view choice : input.choices) {
      body.String(choice);
    }
    body.EndArray();
  }
  if (input.type == SchemaType::kInteger) {
    body.Key("minimum");
    body.Integer(input.minimum);
    body.Key("maximum");
    body.Integer(input.maximum);
  }
  if (input.max_length != 0) {
    body.Key("maxLength");
    body.Integer(static_cast<std::int64_t>(input.max_length));
  }
  if (!input.pattern.empty()) {
    body.Key("pattern");
    body.String(input.pattern);
  }
  body.EndObject();
}

/**
 * @brief Writes an object schema from property definitions.
 * @param body The destination.
 * @param inputs The properties.
 */
void WriteObjectSchema(json::Writer &body, std::span<const InputSpec> inputs) {
  body.BeginObject();
  body.Key("type");
  body.String("object");
  body.Key("properties");
  body.BeginObject();
  for (const InputSpec &input : inputs) {
    body.Key(input.name);
    WritePropertySchema(body, input);
  }
  body.EndObject();
  body.Key("required");
  body.BeginArray();
  for (const InputSpec &input : inputs) {
    if (input.required) {
      body.String(input.name);
    }
  }
  body.EndArray();
  body.Key("additionalProperties");
  body.Bool(false);
  body.EndObject();
}

/**
 * @brief Writes a tool's UTCP input schema.
 * @param body The destination.
 * @param tool The operation.
 */
void WriteUtcpInputs(json::Writer &body, const ToolSpec &tool) {
  if (tool.input_location != InputLocation::kJsonBody) {
    WriteObjectSchema(body, tool.inputs);
    return;
  }
  body.BeginObject();
  body.Key("type");
  body.String("object");
  body.Key("properties");
  body.BeginObject();
  body.Key(kBodyField);
  WriteObjectSchema(body, tool.inputs);
  body.EndObject();
  body.Key("required");
  body.BeginArray();
  body.String(kBodyField);
  body.EndArray();
  body.Key("additionalProperties");
  body.Bool(false);
  body.EndObject();
}

/**
 * @brief Writes the session authentication for a protected UTCP tool.
 * @param body The destination after the `auth` key.
 */
void WriteUtcpAuth(json::Writer &body) {
  body.BeginObject();
  body.Key("auth_type");
  body.String("api_key");
  body.Key("api_key");
  body.String(kSessionPlaceholder);
  body.Key("var_name");
  body.String(kSessionCookie);
  body.Key("location");
  body.String("cookie");
  body.EndObject();
}

/**
 * @brief Writes one UTCP tool.
 *
 * An operation that streams gets UTCP's `sse` call template, which names the
 * kind of its events in `event_type` and has no `http_method`; every other
 * gets the `http` one. Both carry the same URL, headers and authentication.
 *
 * @param body The destination inside the tools array.
 * @param tool The operation.
 */
void WriteUtcpTool(json::Writer &body, const ToolSpec &tool) {
  const bool streams = !tool.event_kind.empty();
  body.BeginObject();
  body.Key("name");
  body.String(tool.name);
  body.Key("description");
  body.String(tool.description);
  body.Key("inputs");
  WriteUtcpInputs(body, tool);
  body.Key("tool_call_template");
  body.BeginObject();
  body.Key("call_template_type");
  body.String(streams ? kSseTemplate : kHttpTemplate);
  body.Key("url");
  body.String(std::string(kOriginPlaceholder) + std::string(tool.path));
  if (streams) {
    body.Key("event_type");
    body.String(tool.event_kind);
  } else {
    body.Key("http_method");
    body.String(http::MethodName(tool.method));
  }
  if (tool.method == http::Method::kPost) {
    body.Key("headers");
    body.BeginObject();
    body.Key("Origin");
    body.String(kOriginPlaceholder);
    body.EndObject();
  }
  if (tool.input_location == InputLocation::kJsonBody) {
    body.Key("content_type");
    body.String("application/json");
    body.Key("body_field");
    body.String(kBodyField);
  }
  if (tool.access == RouteAccess::kSession) {
    body.Key("auth");
    WriteUtcpAuth(body);
  }
  body.EndObject();
  body.EndObject();
}

/**
 * @brief Writes an OpenAPI method name as the key of an operation object.
 * @param body The destination inside a path object.
 * @param method The native HTTP method.
 */
void WriteOpenApiMethod(json::Writer &body, http::Method method) {
  body.Key(method == http::Method::kGet ? "get" : "post");
}

/**
 * @brief Writes an operation's OpenAPI query parameters inside the parameters array.
 * @param body The destination inside the parameters array.
 * @param inputs The query arguments.
 */
void WriteOpenApiParameters(json::Writer &body, std::span<const InputSpec> inputs) {
  for (const InputSpec &input : inputs) {
    body.BeginObject();
    body.Key("name");
    body.String(input.name);
    body.Key("in");
    body.String("query");
    body.Key("description");
    body.String(input.description);
    body.Key("required");
    body.Bool(input.required);
    body.Key("schema");
    WritePropertySchema(body, input);
    body.EndObject();
  }
}

/**
 * @brief Writes the required Origin header of every OpenAPI POST operation.
 * @param body The destination inside the parameters array.
 */
void WriteOpenApiOriginParameter(json::Writer &body) {
  body.BeginObject();
  body.Key("name");
  body.String("Origin");
  body.Key("in");
  body.String("header");
  body.Key("required");
  body.Bool(true);
  body.Key("schema");
  body.BeginObject();
  body.Key("type");
  body.String("string");
  body.Key("enum");
  body.BeginArray();
  body.String(kOriginPlaceholder);
  body.EndArray();
  body.EndObject();
  body.EndObject();
}

/**
 * @brief Writes an operation's OpenAPI request body.
 * @param body The destination after the `requestBody` key.
 * @param tool The operation.
 */
void WriteOpenApiRequestBody(json::Writer &body, const ToolSpec &tool) {
  body.BeginObject();
  body.Key("required");
  body.Bool(true);
  body.Key("content");
  body.BeginObject();
  body.Key("application/json");
  body.BeginObject();
  body.Key("schema");
  WriteObjectSchema(body, tool.inputs);
  body.EndObject();
  body.EndObject();
  body.EndObject();
}

/**
 * @brief Writes one OpenAPI operation.
 * @param body The destination inside a path object.
 * @param tool The operation.
 */
void WriteOpenApiOperation(json::Writer &body, const ToolSpec &tool) {
  WriteOpenApiMethod(body, tool.method);
  body.BeginObject();
  body.Key("operationId");
  body.String(tool.name);
  body.Key("summary");
  body.String(tool.description);
  if (tool.method == http::Method::kPost || tool.input_location == InputLocation::kQuery) {
    body.Key("parameters");
    body.BeginArray();
    if (tool.method == http::Method::kPost) {
      WriteOpenApiOriginParameter(body);
    }
    if (tool.input_location == InputLocation::kQuery) {
      WriteOpenApiParameters(body, tool.inputs);
    }
    body.EndArray();
  }
  if (tool.input_location == InputLocation::kJsonBody) {
    body.Key("requestBody");
    WriteOpenApiRequestBody(body, tool);
  }
  body.Key("security");
  body.BeginArray();
  if (tool.access == RouteAccess::kSession) {
    body.BeginObject();
    body.Key(kSessionCookie);
    body.BeginArray();
    body.EndArray();
    body.EndObject();
  }
  body.EndArray();
  body.Key("responses");
  body.BeginObject();
  body.Key("200");
  body.BeginObject();
  body.Key("description");
  body.String("The native admin response.");
  if (!tool.event_kind.empty()) {
    body.Key("content");
    body.BeginObject();
    body.Key(http::kEventStreamType);
    body.BeginObject();
    body.Key("schema");
    body.BeginObject();
    body.Key("type");
    body.String("string");
    body.EndObject();
    body.EndObject();
    body.EndObject();
  }
  body.EndObject();
  body.EndObject();
  body.EndObject();
}

/**
 * @brief Whether the documents list an operation.
 * @param tool The operation.
 * @param frame The admin's frame.
 * @return `true` if the frame serves the operation's method and path (`Frame::Serves()`).
 */
bool Listed(const ToolSpec &tool, const Frame &frame) { return frame.Serves(tool.method, tool.path); }

}  // namespace

void WriteUtcp(json::Writer &body, const Frame &frame) {
  body.BeginObject();
  body.Key("utcp_version");
  body.String(kUtcpVersion);
  body.Key("manual_version");
  body.String(kManualVersion);
  body.Key("tools");
  body.BeginArray();
  for (const ToolSpec &tool : kTools) {
    if (Listed(tool, frame)) {
      WriteUtcpTool(body, tool);
    }
  }
  body.EndArray();
  body.EndObject();
}

void WriteOpenApi(json::Writer &body, const Frame &frame) {
  body.BeginObject();
  body.Key("openapi");
  body.String("3.1.0");
  body.Key("info");
  body.BeginObject();
  body.Key("title");
  body.String("Previously Admin");
  body.Key("version");
  body.String(kManualVersion);
  body.Key("description");
  body.String("Structured host, configuration and Previous operations through native HTTP.");
  body.EndObject();
  body.Key("servers");
  body.BeginArray();
  body.BeginObject();
  body.Key("url");
  body.String(kOriginPlaceholder);
  body.EndObject();
  body.EndArray();
  body.Key("paths");
  body.BeginObject();
  for (const ToolSpec &tool : kTools) {
    if (!Listed(tool, frame)) {
      continue;
    }
    body.Key(tool.path);
    body.BeginObject();
    WriteOpenApiOperation(body, tool);
    body.EndObject();
  }
  body.EndObject();
  body.Key("components");
  body.BeginObject();
  body.Key("securitySchemes");
  body.BeginObject();
  body.Key(kSessionCookie);
  body.BeginObject();
  body.Key("type");
  body.String("apiKey");
  body.Key("in");
  body.String("cookie");
  body.Key("name");
  body.String(kSessionCookie);
  body.EndObject();
  body.EndObject();
  body.EndObject();
  body.EndObject();
}

}  // namespace prvsly::admin
