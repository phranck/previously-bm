/**
 * @file mcp_routes_test.cpp
 * @brief Tests the authenticated MCP endpoint (`mcp_routes.hpp`) through the frame.
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "core/next/next_images.hpp"
#include "core/settings/settings.h"
#include "host/settings.h"
#include "emulator/previous/machine/next_machine.h"
#include "emulator/previous/machine/next_settings.hpp"
#include "emulator/previous/machine/state.hpp"
#include "interface/admin-emulator/fixed_emulator.hpp"
#include "interface/admin-frame/fixed_platform.hpp"
#include "interface/admin-frame/frame_rig.hpp"
#include "interface/admin-mcp/mcp_routes.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::admin::CookieOf;
using prvsly::admin::FixedEmulator;
using prvsly::admin::FixedPlatform;
using prvsly::admin::McpRoutes;
using prvsly::admin::PowerAction;
using prvsly::admin::Rig;
using prvsly::admin::RigGet;
using prvsly::admin::RigPost;
using prvsly::admin::RigRequest;
using prvsly::admin::RigSent;
using prvsly::admin::SendThrough;
using prvsly::test::Check;

/// The suite's name in every check.
constexpr const char *kName = "MCP routes";
/// The recovery image the start-from tool puts into the first SCSI target.
constexpr std::string_view kDiskImage = "/disks/nextstep-3.3.img";
/// The headers every ordinary MCP call needs, including their line ends.
constexpr std::string_view kMcpHeaders =
    "Accept: application/json, text/event-stream\r\nContent-Type: application/json\r\nMCP-Protocol-Version: 2025-11-25\r\n";

/** @brief A platform whose test-build flag can be changed. */
class TestPlatform final : public prvsly::admin::Platform {
public:
  /** @brief Sets whether the machine is a test build. @param test_build The flag. */
  void SetTestBuild(bool test_build) { m_TestBuild = test_build; }

  /** @brief Delegates the hostname. @return The fixed hostname. */
  [[nodiscard]] std::string_view Hostname() const override { return m_Base.Hostname(); }
  /** @brief Delegates the version. @return The fixed version. */
  [[nodiscard]] std::string_view Version() const override { return m_Base.Version(); }
  /** @brief Delegates the configuration path. @return The fixed path. */
  [[nodiscard]] std::string_view ConfigPath() const override { return m_Base.ConfigPath(); }
  /** @brief Delegates whether the configuration can be read. @return The fixed answer. */
  [[nodiscard]] bool ConfigReadable() const override { return m_Base.ConfigReadable(); }
  /** @brief Delegates random-byte generation. @param out The destination. @return Whether it succeeded. */
  [[nodiscard]] bool FillRandom(std::span<std::uint8_t> out) override { return m_Base.FillRandom(out); }
  /** @brief Delegates power actions. @param action The requested action. */
  void Power(PowerAction action) override { m_Base.Power(action); }

  /** @brief Returns the fixed facts with the test-build flag changed. @return The facts. */
  [[nodiscard]] prvsly::admin::MachineFacts Facts() const override {
    prvsly::admin::MachineFacts facts = m_Base.Facts();
    facts.test_build = m_TestBuild;
    return facts;
  }

private:
  FixedPlatform m_Base;       ///< The delegated implementation.
  bool m_TestBuild = true;    ///< Whether this is a test build; `true` by default.
};

/** @brief One drive request the Previous mock received. */
struct DriveCall {
  unsigned slot = 0;                 ///< The SCSI target.
  int device = 0;                    ///< The `PRVSLY_DRIVE_*` kind.
  std::string path;                  ///< The image path, empty for an ejected drive.
  int write_protected = 0;           ///< The requested protection or `PRVSLY_DRIVE_KEEP_PROTECTION`.
};

/** @brief The requests the Previous mocks received and the state they report. */
struct RequestLog {
  std::vector<std::string> start_from;             ///< Every requested start-from path.
  std::vector<DriveCall> drives;                   ///< Every requested drive change.
  unsigned restarts = 0;                           ///< How often the NeXT was asked to restart.
  unsigned switch_offs = 0;                        ///< How often the NeXT was asked to switch off.
  bool pending = false;                            ///< What `prvsly_next_pending_requests()` returns.
  bool accept_drive = true;                        ///< Whether `prvsly_next_request_drive()` accepts a request.
};

/// The request log shared by the C mocks.
RequestLog s_Requests;
/// Whether the `mcp` setting is on; `true` by default.
bool s_McpEnabled = true;

/** @brief The image path used by the test drive. @return The path. */
prvsly::next::ImagePath DiskImage() {
  prvsly::next::ImagePath path;
  Check(path.Set(kDiskImage), kName, "the test image fits the path buffer");
  return path;
}

/** @brief Drives with the test disk in the first target. @return The test drives. */
prvsly::machine::Drives DrivesWithDisk() {
  prvsly::machine::Drives drives{};
  drives.at(0) = {.device = prvsly::next::ScsiDevice::HardDisk, .inserted = true, .image = DiskImage()};
  return drives;
}

/** @brief Clears the request log and restores the settings used by most tests. */
void ResetRequests() {
  s_Requests = {};
  s_McpEnabled = true;
  prvsly::machine::SetDialog(prvsly::machine::Dialog::None);
}

/** @brief The frame with an MCP route and a signed-in session. */
struct McpRig {
  Rig rig;                                      ///< The frame.
  TestPlatform platform;                        ///< The machine's changeable test-build flag.
  FixedEmulator emulator;                       ///< The NeXT.
  McpRoutes routes{platform, emulator};         ///< The route under test.
  std::string session;                          ///< A signed-in session.

  /** @brief Creates the route and session. */
  McpRig() {
    ResetRequests();
    rig.route_sets.at(0) = &routes;
    session = CookieOf(rig.OpenSession());
  }

  /** @brief Sends a request, checks its head and makes a kept body readable. @param request The request. @return The answer. */
  RigSent Send(const RigRequest &request) {
    RigSent sent = SendThrough(rig, request);
    Check(sent.parsed, kName, "the test request parses");
    if (!sent.source_body.empty()) {
      sent.reply.body = sent.source_body;
    }
    return sent;
  }

  /** @brief Sends a POST with explicit headers. @param body The JSON body. @param headers The additional headers. @return The answer. */
  RigSent PostWithHeaders(std::string_view body, std::string_view headers) {
    RigRequest request = RigPost("/api/mcp", body, session);
    request.extra_headers = std::string(headers);
    return Send(request);
  }

  /** @brief Sends a POST with the ordinary MCP headers. @param body The JSON body. @return The answer. */
  RigSent Post(std::string_view body) { return PostWithHeaders(body, kMcpHeaders); }

  /** @brief Sends a POST without a session or protocol headers. @param body The JSON body. @return The answer. */
  RigSent PostUnsigned(std::string_view body) { return Send(RigPost("/api/mcp", body)); }

  /** @brief Completes initialization before an operation. */
  void Initialize() {
    const RigSent initialized = Post(R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"test","version":"1"}}})");
    Check(initialized.reply.status == 200, kName, "the test initialization succeeds");
    const RigSent ready = Post(R"({"jsonrpc":"2.0","method":"notifications/initialized"})");
    Check(ready.reply.status == 202 && ready.reply.body.empty(), kName, "the test initialized notification succeeds");
  }
};

/** @brief A request without a session is refused before any state or action. */
void TestASessionIsRequired() {
  McpRig rig;
  const RigSent refused = rig.PostUnsigned(R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"test","version":"1"}}})");
  Check(refused.reply.status == 403, kName, "an unsigned call is refused");
  Check(s_Requests.start_from.empty() && s_Requests.drives.empty() && s_Requests.restarts == 0, kName, "and no action runs");
}

/** @brief Initialization and the initialized notification follow MCP 2025-11-25. */
void TestInitialization() {
  McpRig rig;
  const RigSent initialized = rig.Post(R"({"jsonrpc":"2.0","id":"request-1","method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"test","version":"1"}}})");
  Check(initialized.reply.status == 200 && initialized.reply.body.find(R"("protocolVersion":"2025-11-25")") != std::string::npos, kName, "initialize negotiates 2025-11-25");
  Check(initialized.reply.body.find(R"("id":"request-1")") != std::string::npos, kName, "a string ID is returned unchanged");
  Check(initialized.reply.body.find(R"("serverInfo")") != std::string::npos, kName, "and the server names itself");
  const RigSent ready = rig.Post(R"({"jsonrpc":"2.0","method":"notifications/initialized"})");
  Check(ready.reply.status == 202 && ready.reply.body.empty(), kName, "initialized is accepted with no body");
  const RigSent unsupported = rig.Post(R"({"jsonrpc":"2.0","id":2,"method":"initialize","params":{"protocolVersion":"2024-01-01","capabilities":{},"clientInfo":{"name":"test","version":"1"}}})");
  Check(unsupported.reply.body.find(R"("protocolVersion":"2025-11-25")") != std::string::npos, kName, "an unsupported request receives the server's supported version");
}

/** @brief Notifications never receive a JSON-RPC response body. */
void TestNotifications() {
  McpRig rig;
  rig.Initialize();
  const RigSent cancelled = rig.Post(R"({"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":99}})");
  Check(cancelled.reply.status == 202 && cancelled.reply.body.empty(), kName, "an accepted notification has only HTTP 202");
  const RigSent invalid = rig.Post(R"({"jsonrpc":"2.0","method":"notifications/initialized","params":{"unexpected":true}})");
  Check(invalid.reply.status == 400 && invalid.reply.body.empty(), kName, "a refused notification has no JSON-RPC response either");
}

/** @brief Tool discovery names every state and control tool with a constrained schema. */
void TestToolDiscovery() {
  McpRig rig;
  rig.Initialize();
  const RigSent listed = rig.Post(R"({"jsonrpc":"2.0","id":2,"method":"tools/list"})");
  const std::vector<std::string_view> tools{"get_system_state", "start_from_disk", "set_drive", "restart_next", "switch_off_next", "restart_pi", "restart_pi_at_once", "power_off_pi"};
  for (const std::string_view tool : tools) {
    Check(listed.reply.body.find(tool) != std::string::npos, kName, "every control tool is discoverable");
  }
  Check(listed.reply.body.find("additionalProperties") != std::string::npos, kName, "the tools constrain their input");
}

/** @brief The state includes the real dialog, requests, start device and every drive. */
void TestSystemState() {
  McpRig rig;
  rig.Initialize();
  prvsly::machine::SetDialog(prvsly::machine::Dialog::NoStartDiskScsi);
  s_Requests.pending = true;
  const RigSent state = rig.Post(R"({"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"get_system_state","arguments":{}}})");
  Check(state.reply.body.find("no_start_disk_scsi") != std::string::npos, kName, "the dialog is structured, not inferred from pixels");
  Check(state.reply.body.find("nextstep-3.3.img") != std::string::npos, kName, "and the drive image is present");
  Check(state.reply.body.find(R"("pending_requests":true)") != std::string::npos, kName, "and a pending request is visible");
  Check(state.reply.body.find("structuredContent") != std::string::npos, kName, "structured content is returned");
  Check(state.reply.body.find("Test Machine") != std::string::npos, kName, "kernel facts are included");
  Check(state.reply.body.find("abc1234") != std::string::npos, kName, "and the build commit");
  Check(state.reply.body.find("SCSI Disk") != std::string::npos, kName, "the selected start device is named");
  Check(state.reply.body.size() > prvsly::admin::kAnswerBodyBytesMax, kName, "the complete state uses a kept JSON body");
}

/** @brief start_from_disk uses the existing request and reports acceptance, never a Workspace. */
void TestStartFromDisk() {
  McpRig rig;
  rig.Initialize();
  const RigSent accepted = rig.Post(R"({"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"start_from_disk","arguments":{}}})");
  Check(accepted.reply.status == 200 && accepted.reply.body.find(R"("accepted":true)") != std::string::npos, kName, "start_from_disk is accepted");
  Check(s_Requests.start_from.size() == 1 && s_Requests.start_from.front() == kDiskImage, kName, "the existing start-from action gets the test image once");
  Check(accepted.reply.body.find("workspace") == std::string::npos, kName, "acceptance never claims the Workspace");
  const RigSent busy = rig.Post(R"({"jsonrpc":"2.0","id":5,"method":"tools/call","params":{"name":"start_from_disk","arguments":{}}})");
  Check(busy.reply.body.find(R"("accepted":false)") != std::string::npos && busy.reply.body.find(R"("isError":true)") != std::string::npos, kName, "a pending request makes recovery report busy");
  Check(s_Requests.start_from.size() == 1, kName, "and does not queue another recovery");
}

/** @brief set_drive validates and forwards one existing SCSI drive request. */
void TestSetDrive() {
  McpRig rig;
  rig.Initialize();
  const RigSent accepted = rig.Post(R"({"jsonrpc":"2.0","id":6,"method":"tools/call","params":{"name":"set_drive","arguments":{"slot":2,"device":"hard_disk","path":"/disks/work.img","write_protected":false}}})");
  Check(accepted.reply.body.find(R"("accepted":true)") != std::string::npos, kName, "a valid drive request is accepted");
  Check(s_Requests.drives.size() == 1 && s_Requests.drives.front().slot == 2 && s_Requests.drives.front().device == PRVSLY_DRIVE_HARD_DISK && s_Requests.drives.front().path == "/disks/work.img" &&
            s_Requests.drives.front().write_protected == 0,
        kName, "the existing drive action receives every value");
  const RigSent state = rig.Post(R"({"jsonrpc":"2.0","id":60,"method":"tools/call","params":{"name":"get_system_state","arguments":{}}})");
  Check(state.reply.body.find(R"("pending_requests":true)") != std::string::npos, kName, "an accepted drive request is visible as pending");
  s_Requests.pending = false;
  const RigSent ejected = rig.Post(R"({"jsonrpc":"2.0","id":7,"method":"tools/call","params":{"name":"set_drive","arguments":{"slot":2,"device":"none","path":""}}})");
  Check(ejected.reply.body.find(R"("accepted":true)") != std::string::npos, kName, "an empty path ejects a drive");
  Check(s_Requests.drives.size() == 2 && s_Requests.drives.at(1).device == PRVSLY_DRIVE_NONE && s_Requests.drives.at(1).write_protected == PRVSLY_DRIVE_KEEP_PROTECTION, kName, "ejection preserves write protection");
}

/** @brief Invalid drive values and a busy Previous are refused without reaching the request. */
void TestSetDriveRefusals() {
  McpRig rig;
  rig.Initialize();
  const RigSent outside = rig.Post(R"({"jsonrpc":"2.0","id":8,"method":"tools/call","params":{"name":"set_drive","arguments":{"slot":0,"device":"hard_disk","path":"/etc/passwd"}}})");
  Check(outside.reply.body.find("-32602") != std::string::npos, kName, "a path outside /disks is invalid");
  const RigSent mismatch = rig.Post(R"({"jsonrpc":"2.0","id":9,"method":"tools/call","params":{"name":"set_drive","arguments":{"slot":0,"device":"cd_rom","path":"/disks/work.img"}}})");
  Check(mismatch.reply.body.find("-32602") != std::string::npos, kName, "an image that does not match the drive is invalid");
  const RigSent unknown = rig.Post(R"({"jsonrpc":"2.0","id":10,"method":"tools/call","params":{"name":"set_drive","arguments":{"slot":0,"device":"none","path":"","owner":"anyone"}}})");
  Check(unknown.reply.body.find("-32602") != std::string::npos, kName, "an unknown argument is invalid");
  Check(s_Requests.drives.empty(), kName, "invalid requests never reach Previous");
  s_Requests.pending = true;
  const RigSent busy = rig.Post(R"({"jsonrpc":"2.0","id":11,"method":"tools/call","params":{"name":"set_drive","arguments":{"slot":0,"device":"none","path":""}}})");
  Check(busy.reply.body.find(R"("accepted":false)") != std::string::npos && s_Requests.drives.empty(), kName, "a pending request makes a drive change report busy");
}

/** @brief Previous restart and immediate switch-off use their existing requests. */
void TestPreviousControls() {
  McpRig rig;
  rig.Initialize();
  const RigSent restarted = rig.Post(R"({"jsonrpc":"2.0","id":12,"method":"tools/call","params":{"name":"restart_next"}})");
  Check(restarted.reply.body.find(R"("accepted":true)") != std::string::npos && s_Requests.restarts == 1, kName, "restart_next reaches the existing request without arguments");
  s_Requests.pending = false;
  const RigSent stopped = rig.Post(R"({"jsonrpc":"2.0","id":13,"method":"tools/call","params":{"name":"switch_off_next","arguments":{}}})");
  Check(stopped.reply.body.find(R"("accepted":true)") != std::string::npos && s_Requests.switch_offs == 1, kName, "switch_off_next reaches the existing request");
  const RigSent busy = rig.Post(R"({"jsonrpc":"2.0","id":14,"method":"tools/call","params":{"name":"restart_next","arguments":{}}})");
  Check(busy.reply.body.find(R"("accepted":false)") != std::string::npos && s_Requests.restarts == 1, kName, "a pending Previous request refuses another action");
}

/** @brief Pi controls use the same deferred power actions as the admin routes. */
void TestPiControls() {
  McpRig rig;
  rig.Initialize();
  const RigSent restarted = rig.Post(R"({"jsonrpc":"2.0","id":15,"method":"tools/call","params":{"name":"restart_pi","arguments":{}}})");
  Check(restarted.power == PowerAction::kRestart && restarted.reply.closing, kName, "restart_pi waits for NeXTSTEP and sends its answer first");
  const RigSent restarted_now = rig.Post(R"({"jsonrpc":"2.0","id":16,"method":"tools/call","params":{"name":"restart_pi_at_once","arguments":{}}})");
  Check(restarted_now.power == PowerAction::kRestartAtOnce && restarted_now.reply.closing, kName, "restart_pi_at_once uses the immediate existing action");
  const RigSent powered_off = rig.Post(R"({"jsonrpc":"2.0","id":17,"method":"tools/call","params":{"name":"power_off_pi","arguments":{}}})");
  Check(powered_off.power == PowerAction::kPowerOff && powered_off.reply.closing, kName, "power_off_pi uses the clean existing action");
}

/** @brief Invalid JSON, envelopes, methods, tools and parameters become JSON-RPC errors. */
void TestErrors() {
  McpRig rig;
  Check(rig.Post("not json").reply.body.find("-32700") != std::string::npos, kName, "invalid JSON is a parse error");
  Check(rig.Post(R"({"jsonrpc":"2.0","id":5,"method":"unknown"})").reply.body.find("-32601") != std::string::npos, kName, "an unknown method is refused");
  Check(rig.Post(R"({"jsonrpc":"2.0","id":6,"method":"tools/call","params":{"name":"unknown","arguments":{}}})").reply.body.find("-32602") != std::string::npos, kName, "an unknown tool is refused");
  Check(rig.Post(R"({"jsonrpc":"2.0","id":7,"method":"tools/list","unknown":true})").reply.body.find("-32600") != std::string::npos, kName, "an unknown envelope member is an invalid request");
  Check(rig.Post(R"({"jsonrpc":"1.0","id":8,"method":"tools/list"})").reply.body.find("-32600") != std::string::npos, kName, "the wrong JSON-RPC version is an invalid request");
  RigRequest get = RigGet("/api/mcp");
  get.cookie = rig.session;
  Check(rig.Send(get).reply.status == 405, kName, "GET is not offered without SSE");
}

/** @brief Missing and unsupported protocol headers are refused before an action. */
void TestProtocolHeaders() {
  McpRig rig;
  const RigSent missing = rig.PostWithHeaders(R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})", "Accept: application/json, text/event-stream\r\nContent-Type: application/json\r\n");
  Check(missing.reply.status == 400, kName, "a missing protocol version is refused");
  const RigSent unsupported = rig.PostWithHeaders(R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})", "Accept: application/json, text/event-stream\r\nContent-Type: application/json\r\nMCP-Protocol-Version: 2024-01-01\r\n");
  Check(unsupported.reply.status == 400, kName, "an unsupported protocol version is refused");
  const RigSent accept = rig.PostWithHeaders(R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})", "Accept: application/json\r\nContent-Type: application/json\r\nMCP-Protocol-Version: 2025-11-25\r\n");
  Check(accept.reply.status == 400, kName, "an Accept header without SSE support is refused");
  Check(s_Requests.start_from.empty() && s_Requests.drives.empty() && s_Requests.restarts == 0, kName, "no refused header causes an action");
}

/** @brief The F12 menu's MCP setting closes the route at once. */
void TestMcpCanBeDisabled() {
  McpRig rig;
  s_McpEnabled = false;
  const RigSent refused = rig.Post(R"({"jsonrpc":"2.0","id":18,"method":"tools/list"})");
  Check(refused.reply.status == 403, kName, "mcp=0 closes the endpoint without a restart");
  Check(s_Requests.start_from.empty() && s_Requests.drives.empty() && s_Requests.restarts == 0, kName, "and no action runs while MCP is disabled");
}

/** @brief A non-test build keeps the endpoint closed. */
void TestATestBuildIsRequired() {
  McpRig rig;
  rig.platform.SetTestBuild(false);
  const RigSent refused = rig.Post(R"({"jsonrpc":"2.0","id":8,"method":"tools/list"})");
  Check(refused.reply.status == 403, kName, "a release build has no test MCP endpoint");
}

}  // namespace

/** @brief Reads the MCP switch and leaves every other setting at its fallback. @param name The setting key. @param fallback The fallback. @return The mock value. */
extern "C" const char *prvsly_setting_text(const char *name, const char *fallback) {
  return std::string_view{name} == PRVSLY_SETTING_MCP ? (s_McpEnabled ? PRVSLY_SWITCH_ON : PRVSLY_SWITCH_OFF) : fallback;
}

namespace prvsly::machine {

/** @brief Returns the test settings. @return The settings. */
NextSettings ReadNextSettings() { return {.start_from = 1, .drives = DrivesWithDisk()}; }

}  // namespace prvsly::machine

/** @brief Records a start-from request. @param path The requested path. */
extern "C" void prvsly_next_request_start_from(const char *path) {
  s_Requests.start_from.emplace_back(path);
  s_Requests.pending = true;
}

/** @brief Records a drive request. @param slot The target. @param device The kind. @param path The image. @param write_protected The protection. @return Whether it was accepted. */
extern "C" int prvsly_next_request_drive(unsigned slot, int device, const char *path, int write_protected) {
  if (!s_Requests.accept_drive) {
    return 0;
  }
  s_Requests.drives.push_back({.slot = slot, .device = device, .path = path, .write_protected = write_protected});
  s_Requests.pending = true;
  return 1;
}

/** @brief Records a NeXT restart. */
extern "C" void prvsly_next_request_restart() {
  ++s_Requests.restarts;
  s_Requests.pending = true;
}

/** @brief Records an immediate NeXT switch-off. */
extern "C" void prvsly_next_request_switch_off() {
  ++s_Requests.switch_offs;
  s_Requests.pending = true;
}

/** @brief Reports the test's pending state. @return `1` while a request is pending, otherwise `0`. */
extern "C" int prvsly_next_pending_requests() { return s_Requests.pending ? 1 : 0; }

/** @brief Runs every MCP route test. @return The check framework's result. */
int main() {
  TestASessionIsRequired();
  TestInitialization();
  TestNotifications();
  TestToolDiscovery();
  TestSystemState();
  TestStartFromDisk();
  TestSetDrive();
  TestSetDriveRefusals();
  TestPreviousControls();
  TestPiControls();
  TestErrors();
  TestProtocolHeaders();
  TestMcpCanBeDisabled();
  TestATestBuildIsRequired();
  return prvsly::test::Finish();
}
