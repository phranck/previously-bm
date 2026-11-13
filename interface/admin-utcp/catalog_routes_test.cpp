/**
 * @file catalog_routes_test.cpp
 * @brief Tests the shared OpenAPI and UTCP catalog through the admin frame.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/profiler/recording.hpp"
#include "core/settings/settings.h"
#include "core/testing/check.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "emulator/previous/machine/next_settings.hpp"
#include "host/settings.h"
#include "interface/admin-emulator/emulator_routes.hpp"
#include "interface/admin-emulator/fixed_emulator.hpp"
#include "interface/admin-emulator/memory_pictures.hpp"
#include "interface/admin-frame/frame_rig.hpp"
#include "interface/admin-json/json_reader.hpp"
#include "interface/admin-utcp/catalog_routes.hpp"
#include "interface/admin-utcp/system_routes.hpp"
#include "interface/admin-utcp/tool_catalog.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::CatalogRoutes;
using prvsly::admin::CookieOf;
using prvsly::admin::EmulatorRoutes;
using prvsly::admin::FixedEmulator;
using prvsly::admin::MemoryPictures;
using prvsly::admin::Rig;
using prvsly::admin::RigGet;
using prvsly::admin::RigPost;
using prvsly::admin::RigRequest;
using prvsly::admin::RigSent;
using prvsly::admin::SendThrough;
using prvsly::admin::SystemRoutes;
using prvsly::admin::ToolSpec;
using prvsly::test::Check;

/// The suite's name in every check.
constexpr const char *kName = "catalog routes";
/// The UTCP discovery route.
constexpr std::string_view kUtcpPath = "/utcp";
/// The OpenAPI discovery route.
constexpr std::string_view kOpenApiPath = "/openapi.json";
/// The client-side admin origin placeholder.
constexpr std::string_view kOriginPlaceholder = "${PRVSLY_ADMIN_ORIGIN}";
/// The client-side session placeholder.
constexpr std::string_view kSessionPlaceholder = "${PRVSLY_ADMIN_SESSION}";
/// The session cookie's name.
constexpr std::string_view kSessionCookie = "previously_session";
/// The number of operations in the approved catalog.
constexpr std::size_t kToolCount = 30;
/// How many of them are a POST, each of which names the admin's Origin in OpenAPI.
constexpr std::size_t kPostCount = 13;
/// The members UTCP's SSE call template defines (`SseCallTemplate` in the UTCP HTTP plugin's `sse_call_template.py`).
constexpr std::array<std::string_view, 9> kSseTemplateMembers{"call_template_type", "url", "event_type", "reconnect", "retry_timeout", "auth", "headers", "body_field", "header_fields"};

/** @brief Whether the `utcp` setting is on; `true` by default. */
bool s_UtcpEnabled = true;

/** @brief One operation the approved catalog must contain. */
struct ExpectedTool {
  std::string_view name;                 ///< The unique operation name.
  prvsly::http::Method method;           ///< The native HTTP method.
  std::string_view path;                 ///< The native HTTP path.
  prvsly::admin::RouteAccess access;     ///< The existing access level.
  bool native = false;                   ///< Whether `SystemRoutes` dispatches it.
  std::string_view event_kind{};         ///< The kind of the events it streams; empty for an operation answered once, which is the default.
};

/// Every approved read, native control and existing power operation.
constexpr std::array<ExpectedTool, kToolCount> kExpected{{
    {"get_health", prvsly::http::Method::kGet, "/api/health", prvsly::admin::RouteAccess::kPublic},
    {"get_status", prvsly::http::Method::kGet, "/api/status", prvsly::admin::RouteAccess::kSession},
    {"get_session", prvsly::http::Method::kGet, "/api/session", prvsly::admin::RouteAccess::kPublic},
    {"get_update", prvsly::http::Method::kGet, "/api/update", prvsly::admin::RouteAccess::kSession},
    {"get_updates", prvsly::http::Method::kGet, "/api/updates", prvsly::admin::RouteAccess::kSession},
    {"get_pi", prvsly::http::Method::kGet, "/api/pi", prvsly::admin::RouteAccess::kPublic},
    {"get_activity", prvsly::http::Method::kGet, "/api/activity", prvsly::admin::RouteAccess::kPublic},
    {"get_notifications", prvsly::http::Method::kGet, "/api/notifications", prvsly::admin::RouteAccess::kPublic},
    {"get_setup", prvsly::http::Method::kGet, "/api/setup", prvsly::admin::RouteAccess::kSession},
    {"get_files", prvsly::http::Method::kGet, "/api/files", prvsly::admin::RouteAccess::kSession},
    {"get_settled_machine", prvsly::http::Method::kGet, "/api/machine/settled", prvsly::admin::RouteAccess::kSession},
    {"get_log", prvsly::http::Method::kGet, "/api/file/log", prvsly::admin::RouteAccess::kSession},
    {"get_older_log", prvsly::http::Method::kGet, "/api/file/log-older", prvsly::admin::RouteAccess::kSession},
    {"get_test_log", prvsly::http::Method::kGet, "/api/test/log", prvsly::admin::RouteAccess::kSession},
    {"start_profile", prvsly::http::Method::kPost, "/api/test/profile-start", prvsly::admin::RouteAccess::kSession},
    {"stop_profile", prvsly::http::Method::kPost, "/api/test/profile-stop", prvsly::admin::RouteAccess::kSession},
    {"get_profile", prvsly::http::Method::kGet, "/api/test/profile", prvsly::admin::RouteAccess::kSession},
    {"get_system_state", prvsly::http::Method::kGet, "/api/test/system-state", prvsly::admin::RouteAccess::kSession, true},
    {"watch_state", prvsly::http::Method::kGet, "/api/test/events", prvsly::admin::RouteAccess::kSession, true, "state"},
    {"start_from_disk", prvsly::http::Method::kPost, "/api/test/start-from-disk", prvsly::admin::RouteAccess::kSession, true},
    {"set_drive", prvsly::http::Method::kPost, "/api/test/drive", prvsly::admin::RouteAccess::kSession, true},
    {"set_drive_connection", prvsly::http::Method::kPost, "/api/test/drive-connection", prvsly::admin::RouteAccess::kSession, true},
    {"eject_drive", prvsly::http::Method::kPost, "/api/test/drive-eject", prvsly::admin::RouteAccess::kSession, true},
    {"make_blank_floppy", prvsly::http::Method::kPost, "/api/test/blank-floppy", prvsly::admin::RouteAccess::kSession, true},
    {"set_dimension", prvsly::http::Method::kPost, "/api/test/dimension", prvsly::admin::RouteAccess::kSession, true},
    {"restart_next", prvsly::http::Method::kPost, "/api/test/restart-next", prvsly::admin::RouteAccess::kSession, true},
    {"switch_off_next", prvsly::http::Method::kPost, "/api/test/switch-off-next", prvsly::admin::RouteAccess::kSession, true},
    {"restart_pi", prvsly::http::Method::kPost, "/api/reboot", prvsly::admin::RouteAccess::kSession},
    {"restart_pi_at_once", prvsly::http::Method::kPost, "/api/pi/reboot", prvsly::admin::RouteAccess::kSession},
    {"power_off_pi", prvsly::http::Method::kPost, "/api/pi/poweroff", prvsly::admin::RouteAccess::kSession},
}};

/**
 * @brief Reads a bounded JSON string.
 *
 * @param value The JSON value.
 * @return The string, or an empty string for another type or excess length.
 */
std::string TextOf(const std::optional<prvsly::json::Value> &value) {
  std::array<char, 4096> room{};
  const std::optional<std::size_t> length = value ? value->Text(room) : std::nullopt;
  return length ? std::string(room.data(), *length) : std::string{};
}

/**
 * @brief Reads a nested member.
 *
 * @param value The object.
 * @param key The member's name.
 * @return The member, or none.
 */
std::optional<prvsly::json::Value> Member(const std::optional<prvsly::json::Value> &value, std::string_view key) {
  return value ? value->Member(key) : std::nullopt;
}

/**
 * @brief Finds a tool by name.
 *
 * @param tools The UTCP tool array.
 * @param name The operation name.
 * @return The tool, or none.
 */
std::optional<prvsly::json::Value> FindTool(const prvsly::json::Value &tools, std::string_view name) {
  for (std::size_t index = 0; index < tools.Size(); ++index) {
    const std::optional<prvsly::json::Value> tool = tools.At(index);
    if (TextOf(Member(tool, "name")) == name) {
      return tool;
    }
  }
  return std::nullopt;
}

/**
 * @brief Whether a string array contains a value.
 *
 * @param values The JSON array.
 * @param expected The expected string.
 * @return Whether the array contains it.
 */
bool Contains(const std::optional<prvsly::json::Value> &values, std::string_view expected) {
  if (!values) {
    return false;
  }
  for (std::size_t index = 0; index < values->Size(); ++index) {
    if (TextOf(values->At(index)) == expected) {
      return true;
    }
  }
  return false;
}

/**
 * @brief Counts non-overlapping occurrences of a string.
 *
 * @param body The text to search.
 * @param needle The string to count.
 * @return The number of occurrences.
 */
std::size_t CountOccurrences(const std::string &body, std::string_view needle) {
  std::size_t count = 0;
  std::size_t at = 0;
  while ((at = body.find(needle, at)) != std::string::npos) {
    ++count;
    at += needle.size();
  }
  return count;
}

/** @brief A frame with discovery, native system routes and the existing power routes. */
struct CatalogRig {
  Rig rig;                                             ///< The admin frame.
  CatalogRoutes catalog;                               ///< The discovery routes under test.
  FixedEmulator emulator;                              ///< The NeXT.
  SystemRoutes system{rig.platform, emulator};         ///< The native operations.
  MemoryPictures pictures;                             ///< The unused picture store behind the power routes.
  EmulatorRoutes emulator_routes{emulator, pictures, rig.machine, nullptr};  ///< The existing immediate power routes.
  std::string session;                                 ///< A signed-in session.

  /** @brief Creates the routes and a session. */
  CatalogRig() {
    s_UtcpEnabled = true;
    rig.route_sets.at(0) = &catalog;
    rig.route_sets.at(2) = &system;
    session = CookieOf(rig.OpenSession());
  }

  /**
   * @brief Sends a request and makes a kept response body readable.
   *
   * @param request The request.
   * @return The answer.
   */
  RigSent Send(const RigRequest &request) {
    RigSent sent = SendThrough(rig, request);
    Check(sent.parsed, kName, "the test request parses");
    if (!sent.source_body.empty()) {
      sent.reply.body = sent.source_body;
    }
    return sent;
  }

  /**
   * @brief Sends a signed-in GET.
   *
   * @param path The route.
   * @return The answer.
   */
  RigSent Get(std::string_view path) {
    RigRequest request = RigGet(path);
    request.cookie = session;
    return Send(request);
  }
};

/**
 * @brief Checks that a discovery response has the required media and cache headers.
 *
 * @param sent The response.
 */
void CheckJsonHeaders(const RigSent &sent) {
  Check(sent.reply.status == 200, kName, "discovery is served");
  Check(sent.reply.HeadHas("Content-Type: application/json; charset=utf-8"), kName, "discovery is JSON");
  Check(sent.reply.HeadHas("Cache-Control: no-store"), kName, "discovery cannot be cached");
}

/**
 * @brief Checks that neither discovery document carries excluded data or credentials.
 *
 * @param body The discovery document.
 * @param session The real session that must not appear.
 */
void CheckNoExcludedContent(const std::string &body, const std::string &session) {
  for (const std::string_view excluded : std::array<std::string_view, 12>{"/api/test/screen", "/api/activity/stream", "/api/file/wifi", "/api/file/settings", "/api/file/emulator-config", "/api/mcp",
                                          "structuredContent", "jsonrpc", "secret password", "wpa_supplicant", "psk", session}) {
    Check(body.find(excluded) == std::string::npos, kName, "discovery excludes secrets and non-tool resources");
  }
  Check(body.find(kSessionPlaceholder) != std::string::npos, kName, "only the session placeholder appears");
}

/** @brief Session, transport and availability boundaries fail closed. */
void TestAccessAndAvailability() {
  CatalogRig rig;
  Check(rig.Send(RigGet(kUtcpPath)).reply.status == 403, kName, "UTCP requires a session");
  Check(rig.Send(RigGet(kOpenApiPath)).reply.status == 403, kName, "OpenAPI requires a session");
  RigRequest host = RigGet(kUtcpPath);
  host.host = "attacker.example";
  host.cookie = rig.session;
  Check(rig.Send(host).reply.status == 421, kName, "another Host is refused");
  RigRequest origin = RigPost(kUtcpPath, {}, rig.session);
  origin.origin = "http://attacker.example";
  Check(rig.Send(origin).reply.status == 403, kName, "another Origin is refused");
  Check(rig.Get(std::string(kUtcpPath) + "?unexpected=1").reply.status == 400, kName, "an unexpected query is refused");
  RigRequest body = RigGet(kUtcpPath);
  body.cookie = rig.session;
  body.body = R"({"duplicate":1,"duplicate":2})";
  Check(rig.Send(body).reply.status == 400, kName, "a duplicate input member is refused");
  body.body = R"({"unknown":true})";
  Check(rig.Send(body).reply.status == 400, kName, "an unknown input member is refused");
  body.body = "not json";
  Check(rig.Send(body).reply.status == 400, kName, "malformed input is refused");
  body.declared_length = std::to_string(prvsly::admin::kBodyBytesMax + 1);
  Check(rig.Send(body).reply.status == 413, kName, "an oversized input is refused");
  Check(rig.Send(RigPost(kUtcpPath, {}, rig.session)).reply.status == 404, kName, "discovery does not accept POST");
  s_UtcpEnabled = false;
  Check(rig.Get(kUtcpPath).reply.status == 403, kName, "utcp=0 closes UTCP discovery");
  Check(rig.Get(kOpenApiPath).reply.status == 403, kName, "utcp=0 closes OpenAPI discovery");
  Check(rig.Get("/api/health").reply.status == 200, kName, "utcp=0 leaves the existing admin available");
  Check(rig.rig.machine.AccessOf(prvsly::http::Method::kGet, "/api/status") == prvsly::admin::RouteAccess::kSession, kName,
        "utcp=0 does not change existing route access");
}

/** @brief The UTCP document advertises every approved operation with its real access and dispatch. */
void TestUtcpCatalog() {
  CatalogRig rig;
  const RigSent sent = rig.Get(kUtcpPath);
  CheckJsonHeaders(sent);
  Check(sent.reply.body.size() > prvsly::admin::kAnswerBodyBytesMax, kName, "the complete UTCP manual uses a kept body");
  prvsly::json::DocumentOf<8192> document;
  Check(document.Parse(sent.reply.body), kName, "the UTCP manual is valid JSON");
  const prvsly::json::Value root = document.Root();
  Check(TextOf(root.Member("utcp_version")) == "1.0.1", kName, "the UTCP version is explicit");
  Check(TextOf(root.Member("manual_version")) == "1.0.0", kName, "the manual has its own version");
  Check(!root.Member("info"), kName, "the official UTCP model rejects unknown top-level members");
  const std::optional<prvsly::json::Value> tools = root.Member("tools");
  Check(tools && tools->GetKind() == prvsly::json::Kind::kArray && tools->Size() == kToolCount, kName, "every approved tool is present");
  for (const ExpectedTool &expected : kExpected) {
    const std::optional<prvsly::json::Value> tool = tools ? FindTool(*tools, expected.name) : std::nullopt;
    Check(tool.has_value(), kName, "an approved tool is discoverable");
    Check(!TextOf(Member(tool, "description")).empty(), kName, "the tool has a description");
    const std::optional<prvsly::json::Value> call = Member(tool, "tool_call_template");
    if (expected.event_kind.empty()) {
      Check(TextOf(Member(call, "call_template_type")) == "http", kName, "the tool uses native HTTP");
      Check(TextOf(Member(call, "http_method")) == prvsly::http::MethodName(expected.method), kName, "the advertised method matches");
    } else {
      Check(TextOf(Member(call, "call_template_type")) == "sse" && TextOf(Member(call, "event_type")) == expected.event_kind, kName,
            "a streaming tool uses UTCP's SSE template and names the kind of its events");
      Check(call && call->OnlyMembers(kSseTemplateMembers), kName, "and carries only members UTCP's SSE template defines");
    }
    Check(TextOf(Member(call, "url")) == std::string(kOriginPlaceholder) + std::string(expected.path), kName, "the advertised URL uses the origin placeholder");
    if (expected.method == prvsly::http::Method::kPost) {
      Check(TextOf(Member(Member(call, "headers"), "Origin")) == kOriginPlaceholder, kName, "every advertised POST sends the admin Origin");
    }
    const std::optional<prvsly::json::Value> auth = Member(call, "auth");
    if (expected.access == prvsly::admin::RouteAccess::kSession) {
      Check(TextOf(Member(auth, "auth_type")) == "api_key" && TextOf(Member(auth, "api_key")) == kSessionPlaceholder &&
                TextOf(Member(auth, "var_name")) == kSessionCookie && TextOf(Member(auth, "location")) == "cookie",
            kName, "a protected tool carries cookie authentication with a placeholder");
    } else {
      Check(!auth, kName, "a public tool has no authentication requirement");
    }
    const std::optional<prvsly::json::Value> inputs = Member(tool, "inputs");
    Check(TextOf(Member(inputs, "type")) == "object", kName, "every tool has an object input schema");
    Check(Member(inputs, "additionalProperties") && Member(inputs, "additionalProperties")->GetKind() == prvsly::json::Kind::kFalse, kName,
          "unknown tool arguments are refused by the schema");
    if (expected.native) {
      Check(rig.system.AccessOf(expected.method, expected.path) == prvsly::admin::RouteAccess::kSession, kName, "a native operation is dispatched by SystemRoutes");
    } else if (expected.path == "/api/reboot") {
      Check(rig.rig.machine.AccessOf(expected.method, expected.path) == expected.access, kName, "the graceful Pi restart uses MachineRoutes");
    } else if (expected.path == "/api/pi/reboot" || expected.path == "/api/pi/poweroff") {
      Check(rig.emulator_routes.AccessOf(expected.method, expected.path) == expected.access, kName, "an existing power action uses EmulatorRoutes");
    }
  }
  CheckNoExcludedContent(sent.reply.body, rig.session);
}

/** @brief The drive body and existing query inputs have bounded schemas that the official client can call. */
void TestInputSchemas() {
  CatalogRig rig;
  const RigSent sent = rig.Get(kUtcpPath);
  prvsly::json::DocumentOf<8192> document;
  Check(document.Parse(sent.reply.body), kName, "the schema test reads valid UTCP JSON");
  const std::optional<prvsly::json::Value> tools = document.Root().Member("tools");
  const std::optional<prvsly::json::Value> drive = tools ? FindTool(*tools, "set_drive") : std::nullopt;
  const std::optional<prvsly::json::Value> call = Member(drive, "tool_call_template");
  Check(TextOf(Member(call, "body_field")) == "body", kName, "the official client sends the drive object as JSON");
  Check(TextOf(Member(call, "content_type")) == "application/json", kName, "the drive request is JSON");
  const std::optional<prvsly::json::Value> inputs = Member(drive, "inputs");
  Check(Contains(Member(inputs, "required"), "body"), kName, "the drive body argument is required");
  const std::optional<prvsly::json::Value> body = Member(inputs, "properties").value_or(prvsly::json::Value(document, 0)).Member("body");
  const std::optional<prvsly::json::Value> properties = Member(body, "properties");
  Check(properties && properties->Size() == 4, kName, "the native drive body has exactly four properties");
  const std::optional<prvsly::json::Value> slot = Member(properties, "slot");
  Check(TextOf(Member(slot, "type")) == "integer" && Member(slot, "minimum").value_or(prvsly::json::Value(document, 0)).Integer() == 0 &&
            Member(slot, "maximum").value_or(prvsly::json::Value(document, 0)).Integer() == 6,
        kName, "the SCSI slot is bounded from zero through six");
  Check(Contains(Member(body, "required"), "slot") && Contains(Member(body, "required"), "device") && Contains(Member(body, "required"), "path") &&
            !Contains(Member(body, "required"), "write_protected"),
        kName, "drive requirements match the native route");
  const std::optional<prvsly::json::Value> device = Member(properties, "device");
  Check(TextOf(Member(device, "pattern")) == "^(none|hard_disk|cd_rom)$", kName, "only the supported drive kinds are described without exceeding the JSON depth limits");
  const std::optional<prvsly::json::Value> path = Member(properties, "path");
  Check(TextOf(Member(path, "type")) == "string" && Member(path, "maxLength").value_or(prvsly::json::Value(document, 0)).Integer() == 639 &&
            !TextOf(Member(path, "pattern")).empty(),
        kName, "the image path is bounded and constrained");
  Check(Member(body, "additionalProperties") && Member(body, "additionalProperties")->GetKind() == prvsly::json::Kind::kFalse, kName,
        "the drive body rejects unknown properties");
  const std::optional<prvsly::json::Value> connection = tools ? FindTool(*tools, "set_drive_connection") : std::nullopt;
  const std::optional<prvsly::json::Value> connection_body = Member(Member(connection, "inputs"), "properties").value_or(prvsly::json::Value(document, 0)).Member("body");
  const std::optional<prvsly::json::Value> connection_properties = Member(connection_body, "properties");
  Check(connection_properties && connection_properties->Size() == 2, kName, "the connection body has exactly slot and connected");
  const std::optional<prvsly::json::Value> connection_slot = Member(connection_properties, "slot");
  Check(TextOf(Member(connection_slot, "type")) == "integer" && Member(connection_slot, "minimum").value_or(prvsly::json::Value(document, 0)).Integer() == 7 &&
            Member(connection_slot, "maximum").value_or(prvsly::json::Value(document, 0)).Integer() == 9,
        kName, "the connection slot is bounded from seven through nine");
  Check(Contains(Member(connection_body, "required"), "slot") && Contains(Member(connection_body, "required"), "connected"), kName,
        "both connection values are required");
  Check(TextOf(Member(Member(connection_properties, "connected"), "type")) == "boolean", kName, "the connection flag is boolean");
  const std::optional<prvsly::json::Value> eject = tools ? FindTool(*tools, "eject_drive") : std::nullopt;
  const std::optional<prvsly::json::Value> eject_body = Member(Member(eject, "inputs"), "properties").value_or(prvsly::json::Value(document, 0)).Member("body");
  const std::optional<prvsly::json::Value> eject_slot = Member(Member(eject_body, "properties"), "slot");
  Check(eject_slot && TextOf(Member(eject_slot, "type")) == "integer" && Member(eject_slot, "minimum").value_or(prvsly::json::Value(document, 0)).Integer() == 0 &&
            Member(eject_slot, "maximum").value_or(prvsly::json::Value(document, 0)).Integer() == 9,
        kName, "the eject slot covers every drive");
  Check(Contains(Member(eject_body, "required"), "slot"), kName, "the eject slot is required");
  const std::optional<prvsly::json::Value> blank = tools ? FindTool(*tools, "make_blank_floppy") : std::nullopt;
  const std::optional<prvsly::json::Value> blank_body = Member(Member(blank, "inputs"), "properties").value_or(prvsly::json::Value(document, 0)).Member("body");
  const std::optional<prvsly::json::Value> blank_properties = Member(blank_body, "properties");
  Check(blank_properties && blank_properties->Size() == 2, kName, "the blank floppy body has exactly bytes and write_protected");
  const std::optional<prvsly::json::Value> bytes = Member(blank_properties, "bytes");
  Check(TextOf(Member(bytes, "type")) == "string" && Member(bytes, "maxLength").value_or(prvsly::json::Value(document, 0)).Integer() == 7 &&
            TextOf(Member(bytes, "pattern")) == "^(737280|1474560|2949120)$",
        kName, "the blank floppy schema allows exactly the three formats and no intermediate size");
  Check(Contains(Member(blank_body, "required"), "bytes") && !Contains(Member(blank_body, "required"), "write_protected"), kName,
        "the blank floppy size is required and protection is optional");
  Check(TextOf(Member(Member(blank_properties, "write_protected"), "type")) == "boolean", kName, "the blank floppy protection is boolean");
  const std::optional<prvsly::json::Value> dimension = tools ? FindTool(*tools, "set_dimension") : std::nullopt;
  const std::optional<prvsly::json::Value> dimension_body = Member(Member(dimension, "inputs"), "properties").value_or(prvsly::json::Value(document, 0)).Member("body");
  const std::optional<prvsly::json::Value> dimension_properties = Member(dimension_body, "properties");
  Check(dimension_properties && dimension_properties->Size() == 3, kName, "the dimension body has exactly enabled, memory_mb and rom");
  Check(TextOf(Member(Member(dimension_properties, "enabled"), "type")) == "boolean" && Contains(Member(dimension_body, "required"), "enabled"), kName,
        "the dimension enable flag is boolean and required");
  const std::optional<prvsly::json::Value> memory = Member(dimension_properties, "memory_mb");
  Check(TextOf(Member(memory, "type")) == "integer" && Member(memory, "minimum").value_or(prvsly::json::Value(document, 0)).Integer() == 4 &&
            Member(memory, "maximum").value_or(prvsly::json::Value(document, 0)).Integer() == 64,
        kName, "the dimension memory is bounded from 4 to 64 MB");
  Check(Member(Member(dimension_properties, "rom"), "maxLength").value_or(prvsly::json::Value(document, 0)).Integer() == 639, kName,
        "the dimension ROM path is bounded");
  const std::optional<prvsly::json::Value> update = tools ? FindTool(*tools, "get_update") : std::nullopt;
  const std::optional<prvsly::json::Value> update_properties = Member(Member(update, "inputs"), "properties");
  Check(Contains(Member(Member(update_properties, "check"), "enum"), "1") && !Contains(Member(Member(update, "inputs"), "required"), "check"), kName,
        "the update check is an optional constrained query argument");
  const std::optional<prvsly::json::Value> settled = tools ? FindTool(*tools, "get_settled_machine") : std::nullopt;
  const std::optional<prvsly::json::Value> settled_properties = Member(Member(settled, "inputs"), "properties");
  for (const std::string_view parameter : {"kind", "turbo", "colour", "dimensions", "mhz", "memory", "banks", "dsp", "dsp_memory", "floppy", "optical", "ethernet", "socket", "printer"}) {
    const std::optional<prvsly::json::Value> schema = Member(settled_properties, parameter);
    Check(schema && TextOf(Member(schema, "type")) == "string", kName, "a settled-machine query argument is described");
    Check((Member(schema, "maxLength") && Member(schema, "maxLength")->Integer().value_or(0) > 0) || Member(schema, "enum"), kName,
          "a settled-machine string is bounded");
  }
  const std::optional<prvsly::json::Value> profile = tools ? FindTool(*tools, "start_profile") : std::nullopt;
  const std::optional<prvsly::json::Value> period = Member(Member(Member(profile, "inputs"), "properties"), "period_us");
  const std::string longest_period = std::to_string(prvsly::profiler::kPeriodMaxUs);
  Check(TextOf(Member(period, "description")) == "The microseconds between two samples of a core, from " + std::to_string(prvsly::profiler::kPeriodMinUs) + " to " + longest_period + "; " +
                                                     std::to_string(prvsly::profiler::kPeriodDefaultUs) + " if omitted.",
        kName, "the sampling period's description names the range and the default the recorder has");
  Check(TextOf(Member(period, "type")) == "string" && TextOf(Member(period, "pattern")) == "^[0-9]{1," + std::to_string(longest_period.size()) + "}$" &&
            Member(period, "maxLength").value_or(prvsly::json::Value(document, 0)).Integer() == static_cast<std::int64_t>(longest_period.size()) &&
            !Contains(Member(Member(profile, "inputs"), "required"), "period_us"),
        kName, "the sampling period is an optional query argument of as many digits as the longest period has");
  const std::optional<prvsly::json::Value> restart = tools ? FindTool(*tools, "restart_next") : std::nullopt;
  const std::optional<prvsly::json::Value> restart_inputs = Member(restart, "inputs");
  Check(Member(restart_inputs, "properties") && Member(restart_inputs, "properties")->Size() == 0, kName, "a no-argument action accepts no properties");
  Check(!Member(Member(restart, "tool_call_template"), "body_field"), kName, "a no-argument action sends no body");
}

/** @brief OpenAPI describes the same operations, request bodies and cookie boundary as UTCP. */
void TestOpenApiCatalog() {
  std::array<char, 131072> probe{};
  prvsly::json::Writer writer(probe);
  prvsly::admin::WriteOpenApi(writer);
  Check(!writer.Failed(), kName, "the OpenAPI writer succeeds with a large destination");
  Check(writer.Written().size() <= prvsly::admin::kJsonBodyBytesMax, kName, "the OpenAPI document fits a kept body");
  CatalogRig rig;
  const RigSent sent = rig.Get(kOpenApiPath);
  CheckJsonHeaders(sent);
  Check(sent.reply.body.size() > prvsly::admin::kAnswerBodyBytesMax, kName, "the complete OpenAPI document uses a kept body");
  Check(sent.reply.body.find(R"("openapi":"3.1.0")") != std::string::npos, kName, "OpenAPI 3.1 is declared");
  Check(sent.reply.body.find(R"("servers":[{"url":"${PRVSLY_ADMIN_ORIGIN}"}])") != std::string::npos, kName, "the OpenAPI server uses the origin placeholder");
  Check(sent.reply.body.find(R"("previously_session":{"type":"apiKey","in":"cookie","name":"previously_session"})") != std::string::npos, kName,
        "the OpenAPI cookie scheme is present");
  for (const ExpectedTool &expected : kExpected) {
    const std::string method(expected.method == prvsly::http::Method::kGet ? "get" : "post");
    const std::string operation = "\"" + std::string(expected.path) + "\":{\"" + method + "\":{";
    Check(sent.reply.body.find(operation) != std::string::npos, kName, "OpenAPI and UTCP share an operation");
    Check(sent.reply.body.find("\"operationId\":\"" + std::string(expected.name) + "\"") != std::string::npos, kName, "the OpenAPI operation keeps the catalog name");
    const std::string security = expected.access == prvsly::admin::RouteAccess::kSession ? R"("security":[{"previously_session":[]}])" : R"("security":[])";
    Check(sent.reply.body.find(security) != std::string::npos, kName, "the OpenAPI operation keeps its access level");
  }
  Check(CountOccurrences(sent.reply.body, R"("name":"Origin","in":"header","required":true,"schema":{"type":"string","enum":["${PRVSLY_ADMIN_ORIGIN}"]})") == kPostCount,
        kName, "every OpenAPI POST requires the admin Origin header");
  Check(sent.reply.body.find(R"("requestBody":{"required":true,"content":{"application/json":{"schema":)") != std::string::npos, kName,
        "the drive operation has a JSON request body");
  Check(sent.reply.body.find(R"("maximum":6)") != std::string::npos && sent.reply.body.find(R"("maxLength":639)") != std::string::npos &&
            sent.reply.body.find(R"("additionalProperties":false)") != std::string::npos,
        kName, "OpenAPI carries the bounded drive schema");
  Check(CountOccurrences(sent.reply.body, R"("pattern":"^(737280|1474560|2949120)$")") == 1, kName, "OpenAPI carries the exact blank floppy sizes");
  Check(CountOccurrences(sent.reply.body, R"("200":{"description":"The native admin response.","content":{"text/event-stream":{"schema":{"type":"string"}}}})") == 1 &&
            sent.reply.body.find(R"("/api/test/events":{"get":{"operationId":"watch_state")") != std::string::npos,
        kName, "OpenAPI names the one stream's answer as an event stream");
  Check(sent.reply.body.find(kSessionPlaceholder) == std::string::npos, kName, "OpenAPI names the cookie without carrying a session value");
  for (const std::string_view excluded : std::array<std::string_view, 12>{"/api/test/screen", "/api/activity/stream", "/api/file/wifi", "/api/file/settings", "/api/file/emulator-config", "/api/mcp",
                                          "structuredContent", "jsonrpc", "secret password", "wpa_supplicant", "psk", rig.session}) {
    Check(sent.reply.body.find(excluded) == std::string::npos, kName, "OpenAPI excludes secrets and non-tool resources");
  }
}

}  // namespace

/**
 * @brief Reads the UTCP switch and leaves every other setting at its fallback.
 *
 * @param name The setting key.
 * @param fallback The fallback.
 * @return The mock value.
 */
extern "C" const char *prvsly_setting_text(const char *name, const char *fallback) {
  return std::string_view{name} == "utcp" ? (s_UtcpEnabled ? PRVSLY_SWITCH_ON : PRVSLY_SWITCH_OFF) : fallback;
}

namespace prvsly::machine {

/**
 * @brief Accepts a NeXTdimension change without running it.
 * @param change The board's state, memory and ROM.
 * @return `true`, as if no earlier change waits.
 */
bool RequestDimension(const DimensionChange &change) {
  static_cast<void>(change);
  return true;
}

}  // namespace prvsly::machine

/**
 * @brief Accepts a start-from request without running it.
 * @param path The requested path.
 */
extern "C" void prvsly_next_request_start_from(const char *path) { static_cast<void>(path); }

/**
 * @brief Accepts a drive request without running it.
 *
 * @param slot The target.
 * @param device The kind.
 * @param path The image.
 * @param write_protected The protection.
 * @return `1` for the unused dispatch-test mock.
 */
extern "C" int prvsly_next_request_drive(unsigned slot, int device, const char *path, int write_protected) {
  static_cast<void>(slot);
  static_cast<void>(device);
  static_cast<void>(path);
  static_cast<void>(write_protected);
  return 1;
}

/** @brief Accepts an optical or floppy connection change without running it. */
extern "C" int prvsly_next_request_drive_connection(unsigned slot, int connected) {
  static_cast<void>(slot);
  static_cast<void>(connected);
  return 1;
}

/** @brief Accepts a drive eject without running it. */
extern "C" int prvsly_next_request_eject(unsigned slot) {
  static_cast<void>(slot);
  return 1;
}

/** @brief Accepts a blank floppy creation without running it. */
extern "C" int prvsly_next_request_blank_floppy(unsigned bytes, int write_protected) {
  static_cast<void>(bytes);
  static_cast<void>(write_protected);
  return 1;
}

/** @brief Accepts a NeXT restart without running it. */
extern "C" void prvsly_next_request_restart() {}

/** @brief Accepts an immediate NeXT switch-off without running it. */
extern "C" void prvsly_next_request_switch_off() {}

/**
 * @brief Reports no pending request.
 * @return `0`.
 */
extern "C" int prvsly_next_pending_requests() { return 0; }

/**
 * @brief Runs every catalog route test.
 * @return The check framework's result.
 */
int main() {
  TestAccessAndAvailability();
  TestUtcpCatalog();
  TestInputSchemas();
  TestOpenApiCatalog();
  return prvsly::test::Finish();
}
