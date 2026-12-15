/**
 * @file catalog_routes_test.cpp
 * @brief Tests the shared OpenAPI and UTCP catalog through the admin frame, as a release and as a test build have it.
 *
 * A release has no `TestRoutes`, so its documents leave out the test loop's
 * operations; a test build has them and lists them. Each rig gives its frame
 * the sets this test can build and a stand-in for the rest, so every
 * operation the documents list is one its frame answers.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/profiler/recording.hpp"
#include "core/profiler/recording_bytes.hpp"
#include "core/settings/settings.h"
#include "core/settings/utcp_open.hpp"
#include "core/testing/check.hpp"
#include "emulator/previous/machine/cockpit.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "emulator/previous/machine/next_settings.hpp"
#include "host/settings.h"
#include "interface/admin-emulator/emulator_routes.hpp"
#include "interface/admin-emulator/fixed_emulator.hpp"
#include "interface/admin-emulator/memory_pictures.hpp"
#include "interface/admin-frame/body_leases.hpp"
#include "interface/admin-frame/frame_rig.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-json/json_reader.hpp"
#include "interface/admin-test/test_machine.hpp"
#include "interface/admin-test/test_routes.hpp"
#include "interface/admin-utcp/catalog_routes.hpp"
#include "interface/admin-utcp/system_routes.hpp"
#include "interface/admin-utcp/tool_catalog.hpp"
#include "interface/test-api/test_reply.hpp"

#include <algorithm>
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
using prvsly::admin::Routes;
using prvsly::admin::RouteAccess;
using prvsly::admin::SendThrough;
using prvsly::admin::SystemRoutes;
using prvsly::admin::TestRoutes;
using prvsly::http::Method;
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
/// The members UTCP's SSE call template defines (`SseCallTemplate` in the UTCP HTTP plugin's `sse_call_template.py`).
constexpr std::array<std::string_view, 9> kSseTemplateMembers{"call_template_type", "url", "event_type", "reconnect", "retry_timeout", "auth", "headers", "body_field", "header_fields"};
/// The OpenAPI parameter every POST operation names the admin's Origin with, once per POST.
constexpr std::string_view kOpenApiOriginParameter = R"("name":"Origin","in":"header","required":true,"schema":{"type":"string","enum":["${PRVSLY_ADMIN_ORIGIN}"]})";

/** @brief Which build of the admin a rig stands for. */
enum class Build : std::uint8_t {
  kRelease,  ///< A release, whose frame has no `TestRoutes`.
  kTest,     ///< A test build (`PRVSLY_TEST_API`), whose frame has `TestRoutes` after every other set; the default.
};

/// Both builds, the release first.
constexpr std::array<Build, 2> kBuilds{Build::kRelease, Build::kTest};

/** @brief Which set of routes has an operation's route in a rig of this test. */
enum class Owner : std::uint8_t {
  kFrame,      ///< The frame itself.
  kMachine,    ///< `MachineRoutes`.
  kEmulator,   ///< `EmulatorRoutes`.
  kCatalog,    ///< Cockpit operations served alongside discovery.
  kSystem,     ///< `SystemRoutes`, which dispatches the structured operations.
  kTest,       ///< `TestRoutes`, which only a test build has.
  kElsewhere,  ///< A set this test does not build, for which `StandInRoutes` stands in; the default.
};

/** @brief One operation the approved catalog must contain. */
struct ExpectedTool {
  std::string_view name;                 ///< The unique operation name.
  Method method;                         ///< The native HTTP method.
  std::string_view path;                 ///< The native HTTP path.
  RouteAccess access;                    ///< The existing access level.
  Owner owner = Owner::kElsewhere;       ///< The set that has its route; `kElsewhere` by default.
  std::string_view event_kind{};         ///< The kind of the events it streams; empty for an operation answered once, which is the default.
};

/// Every approved read, native control and existing power operation, of both builds.
constexpr std::array<ExpectedTool, 40> kExpected{{
    {"get_health", Method::kGet, "/api/health", RouteAccess::kPublic, Owner::kFrame},
    {"get_status", Method::kGet, "/api/status", RouteAccess::kSession, Owner::kMachine},
    {"get_session", Method::kGet, "/api/session", RouteAccess::kPublic, Owner::kFrame},
    {"get_update", Method::kGet, "/api/update", RouteAccess::kSession},
    {"get_updates", Method::kGet, "/api/updates", RouteAccess::kSession},
    {"set_updates", Method::kPost, "/api/updates", RouteAccess::kSession},
    {"look_for_updates", Method::kPost, "/api/updates/look", RouteAccess::kSession},
    {"get_update_notes", Method::kGet, "/api/update/notes", RouteAccess::kSession},
    {"install_update", Method::kPost, "/api/update", RouteAccess::kSession},
    {"get_pi", Method::kGet, "/api/pi", RouteAccess::kPublic},
    {"get_activity", Method::kGet, "/api/activity", RouteAccess::kPublic},
    {"get_notifications", Method::kGet, "/api/notifications", RouteAccess::kPublic},
    {"get_setup", Method::kGet, "/api/setup", RouteAccess::kSession},
    {"get_files", Method::kGet, "/api/files", RouteAccess::kSession},
    {"get_settled_machine", Method::kGet, "/api/machine/settled", RouteAccess::kSession},
    {"get_log", Method::kGet, "/api/file/log", RouteAccess::kSession},
    {"get_older_log", Method::kGet, "/api/file/log-older", RouteAccess::kSession},
    {"get_test_log", Method::kGet, "/api/test/log", RouteAccess::kSession, Owner::kTest},
    {"get_firmware_config", Method::kGet, "/api/test/firmware-config", RouteAccess::kSession, Owner::kTest},
    {"start_profile", Method::kPost, "/api/test/profile-start", RouteAccess::kSession, Owner::kTest},
    {"stop_profile", Method::kPost, "/api/test/profile-stop", RouteAccess::kSession, Owner::kTest},
    {"get_profile", Method::kGet, "/api/test/profile", RouteAccess::kSession, Owner::kTest},
    {"hold_card", Method::kPost, "/api/test/card-hold", RouteAccess::kSession, Owner::kTest},
    {"hold_log", Method::kPost, "/api/test/log-hold", RouteAccess::kSession, Owner::kTest},
    {"hold_admin", Method::kPost, "/api/test/admin-hold", RouteAccess::kSession, Owner::kTest},
    {"get_cockpit", Method::kGet, "/api/cockpit", RouteAccess::kSession, Owner::kCatalog},
    {"operate_cockpit", Method::kPost, "/api/cockpit/action", RouteAccess::kSession, Owner::kCatalog},
    {"get_system_state", Method::kGet, "/api/test/system-state", RouteAccess::kSession, Owner::kSystem},
    {"watch_state", Method::kGet, "/api/test/events", RouteAccess::kSession, Owner::kSystem, "state"},
    {"start_from_disk", Method::kPost, "/api/test/start-from-disk", RouteAccess::kSession, Owner::kSystem},
    {"set_drive", Method::kPost, "/api/test/drive", RouteAccess::kSession, Owner::kSystem},
    {"set_drive_connection", Method::kPost, "/api/test/drive-connection", RouteAccess::kSession, Owner::kSystem},
    {"eject_drive", Method::kPost, "/api/test/drive-eject", RouteAccess::kSession, Owner::kSystem},
    {"make_blank_floppy", Method::kPost, "/api/test/blank-floppy", RouteAccess::kSession, Owner::kSystem},
    {"set_dimension", Method::kPost, "/api/test/dimension", RouteAccess::kSession, Owner::kSystem},
    {"restart_next", Method::kPost, "/api/test/restart-next", RouteAccess::kSession, Owner::kSystem},
    {"switch_off_next", Method::kPost, "/api/test/switch-off-next", RouteAccess::kSession, Owner::kSystem},
    {"restart_pi", Method::kPost, "/api/reboot", RouteAccess::kSession, Owner::kMachine},
    {"restart_pi_at_once", Method::kPost, "/api/pi/reboot", RouteAccess::kSession, Owner::kEmulator},
    {"power_off_pi", Method::kPost, "/api/pi/poweroff", RouteAccess::kSession, Owner::kEmulator},
}};

/**
 * @brief Whether a build has an operation's route.
 * @param tool The operation.
 * @param build The build.
 * @return `true` in a test build, and in a release for every operation `TestRoutes` does not have.
 */
constexpr bool InBuild(const ExpectedTool &tool, Build build) { return build == Build::kTest || tool.owner != Owner::kTest; }

/**
 * @brief How many operations a build's documents list.
 * @param build The build.
 * @return The entries of `kExpected` the build has (`InBuild()`).
 */
std::size_t ToolCountIn(Build build) {
  return static_cast<std::size_t>(std::ranges::count_if(kExpected, [build](const ExpectedTool &tool) { return InBuild(tool, build); }));
}

/**
 * @brief How many of a build's operations are a POST, each of which names the admin's Origin in OpenAPI.
 * @param build The build.
 * @return The entries of `kExpected` the build has whose method is `POST`.
 */
std::size_t PostCountIn(Build build) {
  return static_cast<std::size_t>(std::ranges::count_if(kExpected, [build](const ExpectedTool &tool) { return InBuild(tool, build) && tool.method == Method::kPost; }));
}

/** @brief Stands in for the sets of routes this test does not build: it has every route `kExpected` names as `Owner::kElsewhere`, and answers each with `{"ok":true}`. */
class StandInRoutes final : public Routes {
public:
  /**
   * @brief Which routes the set has.
   * @param method The method.
   * @param path The path.
   * @return The access `kExpected` names for an operation of `Owner::kElsewhere` with this method and path; `kNone` for any other.
   */
  [[nodiscard]] RouteAccess AccessOf(Method method, std::string_view path) const override {
    const auto found = std::ranges::find_if(kExpected, [&](const ExpectedTool &tool) { return tool.owner == Owner::kElsewhere && tool.method == method && tool.path == path; });
    return found == kExpected.end() ? RouteAccess::kNone : found->access;
  }

  /**
   * @brief Answers a route of the set.
   * @param request The request, which the set does not read.
   * @param answer Where `{"ok":true}` goes.
   */
  void Handle(const prvsly::admin::Request &request, prvsly::admin::Answer &answer) override {
    static_cast<void>(request);
    answer.Succeed();
  }
};

/** @brief A test machine that does nothing: no picture, no log, no memory for a profile and none recorded. */
class IdleTestMachine final : public prvsly::admin::TestMachine {
public:
  /** @brief Takes no picture. @return A `200` reply and no picture, the defaults of `TestApiScreenshot`. */
  [[nodiscard]] prvsly::TestApiScreenshot Screen() override { return {}; }

  /** @brief Takes no picture of the cube's display. @return A `200` reply and no picture, as `Screen()`. */
  [[nodiscard]] prvsly::TestApiScreenshot CubeScreen() override { return {}; }

  /** @brief Presses no key. @param query The query, which it does not read. @return A `200` reply. */
  [[nodiscard]] prvsly::TestApiReply Key(std::string_view query) override {
    static_cast<void>(query);
    return {};
  }

  /** @brief Moves no mouse. @param query The query, which it does not read. @return A `200` reply. */
  [[nodiscard]] prvsly::TestApiReply Mouse(std::string_view query) override {
    static_cast<void>(query);
    return {};
  }

  /** @brief Shows no test card. @param query The query, which it does not read. @return A `200` reply. */
  [[nodiscard]] prvsly::TestApiReply Card(std::string_view query) override {
    static_cast<void>(query);
    return {};
  }

  /** @brief Removes no file. @return A `200` reply. */
  [[nodiscard]] prvsly::TestApiReply RemoveWifi() override { return {}; }

  /** @brief Removes no password. @return A `200` reply. */
  [[nodiscard]] prvsly::TestApiReply RemovePassword() override { return {}; }

  /** @brief Removes no CD image. @param name The image's name, which it does not read. @return `DiscRemoval::kAbsent`. */
  [[nodiscard]] prvsly::admin::DiscRemoval RemoveDisc(std::string_view name) override {
    static_cast<void>(name);
    return prvsly::admin::DiscRemoval::kAbsent;
  }

  /** @brief Removes no system's disk. @param system The system, which it does not read. @return `DiskFileRemoval::kAbsent`. */
  [[nodiscard]] prvsly::admin::DiskFileRemoval RemoveSystem(const prvsly::admin::KnownSystem &system) override {
    static_cast<void>(system);
    return prvsly::admin::DiskFileRemoval::kAbsent;
  }

  /** @brief Hashes no system's disk. @param system The system, which it does not read. @param from Where to go on from, which it does not read. @return `DigestOutcome::kAbsent`. */
  [[nodiscard]] prvsly::admin::SystemDigest DigestSystem(const prvsly::admin::KnownSystem &system, std::uint64_t from) override {
    static_cast<void>(system);
    static_cast<void>(from);
    return {.outcome = prvsly::admin::DigestOutcome::kAbsent};
  }

  /** @brief Removes no copy. @param name The copy's name, which it does not read. @return `DiskFileRemoval::kAbsent`. */
  [[nodiscard]] prvsly::admin::DiskFileRemoval RemoveBackup(std::string_view name) override {
    static_cast<void>(name);
    return prvsly::admin::DiskFileRemoval::kAbsent;
  }

  /** @brief Makes no test disk. @param system The system, which it does not read. @return `TestDiskMaking::kFailed`. */
  [[nodiscard]] prvsly::admin::TestDiskMaking MakeDisk(const prvsly::admin::KnownSystem &system) override {
    static_cast<void>(system);
    return prvsly::admin::TestDiskMaking::kFailed;
  }

  /** @brief Has no log. @return `BodyOpen::kAbsent`, the default of `OpenedBody`. */
  [[nodiscard]] prvsly::admin::OpenedBody OpenLog() override { return {}; }

  /** @brief Has no firmware settings. @return `BodyOpen::kAbsent`, the default of `OpenedBody`. */
  [[nodiscard]] prvsly::admin::OpenedBody OpenFirmwareConfig() override { return {}; }

  /** @brief Writes no firmware settings. @param text The new file, which it does not read. @return A `200` reply. */
  [[nodiscard]] prvsly::TestApiReply ReplaceFirmwareConfig(std::string_view text) override {
    static_cast<void>(text);
    return {};
  }

  /** @brief Has no file of a card's first start. @param file The file, which it does not look for. @return `BodyOpen::kAbsent`, the default of `OpenedBody`. */
  [[nodiscard]] prvsly::admin::OpenedBody OpenFirstStartFile(prvsly::FirstStartFile file) override {
    static_cast<void>(file);
    return {};
  }

  /** @brief Writes no file of a card's first start. @param file The file, which it does not write. @param text The new file, which it does not read. @return A `200` reply. */
  [[nodiscard]] prvsly::TestApiReply ReplaceFirstStartFile(prvsly::FirstStartFile file, std::string_view text) override {
    static_cast<void>(file);
    static_cast<void>(text);
    return {};
  }

  /** @brief Removes no file of a card's first start. @param file The file, which it does not remove. @return A `200` reply. */
  [[nodiscard]] prvsly::TestApiReply RemoveFirstStartFile(prvsly::FirstStartFile file) override {
    static_cast<void>(file);
    return {};
  }

  /** @brief Shows no claim code. @return `std::nullopt`. */
  [[nodiscard]] std::optional<std::string_view> ClaimCode() override { return std::nullopt; }

  /** @brief Starts no profile. @param period_us The period, which it does not read. @return `ProfileStart::kNoMemory`. */
  [[nodiscard]] prvsly::admin::ProfileStart StartProfile(std::uint32_t period_us) override {
    static_cast<void>(period_us);
    return prvsly::admin::ProfileStart::kNoMemory;
  }

  /** @brief Stops no profile. @return `ProfileStop::kNotRecording`, the default of `ProfileStopped`. */
  [[nodiscard]] prvsly::admin::ProfileStopped StopProfile() override { return {}; }

  /** @brief Hands no recording over. @param recording Where it would go, which stays as it was. @return `ProfileOpen::kNone`. */
  [[nodiscard]] prvsly::admin::ProfileOpen OpenProfile(prvsly::profiler::RecordingBytes &recording) override {
    static_cast<void>(recording);
    return prvsly::admin::ProfileOpen::kNone;
  }

  /** @brief Holds no card. @param ms How long, which it does not read. @return `true`, as if the hold were asked for. */
  [[nodiscard]] bool HoldCard(std::uint32_t ms) override {
    static_cast<void>(ms);
    return true;
  }

  /** @brief Holds no log writer. @param ms How long, which it does not read. @return `true`, as if the hold were asked for. */
  [[nodiscard]] bool HoldLog(std::uint32_t ms) override {
    static_cast<void>(ms);
    return true;
  }

  /** @brief Holds no admin. @param ms How long, which it does not read. */
  void HoldAdmin(std::uint32_t ms) override { static_cast<void>(ms); }

  /** @brief Keeps no start counter. @return `0`, a count of none. */
  [[nodiscard]] unsigned KeepStartsAtNextRestart() override { return 0; }
};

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

/** @brief A frame with discovery, the native system routes, the machine's and the existing power routes, a stand-in for the other sets, and in a test build the test loop's routes. */
struct CatalogRig {
  Rig rig;                                             ///< The admin frame, given the sets of `sets` once they are made.
  CatalogRoutes catalog{*rig.frame};                   ///< The discovery routes under test, over the frame; it asks the frame only while it answers, after `sets` are given to it.
  FixedEmulator emulator;                              ///< The NeXT.
  SystemRoutes system{rig.platform, emulator};         ///< The native operations.
  MemoryPictures pictures;                             ///< The unused picture store behind the power routes.
  EmulatorRoutes emulator_routes{emulator, pictures, rig.machine, nullptr};  ///< The existing immediate power routes.
  StandInRoutes elsewhere;                             ///< The routes of the sets this test does not build.
  IdleTestMachine test_machine;                        ///< What the test loop's routes drive.
  TestRoutes test_routes{test_machine};                ///< The test loop's routes, which only a test build gives the frame.
  std::array<Routes *, 6> sets{&catalog, &system, &rig.machine, &emulator_routes, &elsewhere, &test_routes};  ///< Every set the frame may be given, the test loop's last, so a release takes all but the last.
  std::string session;                                 ///< A signed-in session.

  /**
   * @brief Gives the frame the sets of a build, and opens a session.
   * @param build The build the rig stands for; a test build by default.
   */
  explicit CatalogRig(Build build = Build::kTest) {
    prvsly::SetUtcpOpen(true);
    const std::span<Routes *const> given = build == Build::kTest ? std::span<Routes *const>(sets) : std::span<Routes *const>(sets).first(sets.size() - 1);
    // The frame `catalog` refers to is replaced in its place, so the catalog asks the one made here.
    rig.frame.emplace(rig.platform, &rig.password, rig.sessions, rig.attempts, given);
    session = CookieOf(rig.OpenSession());
  }

  /**
   * @brief The set this rig has an operation's route in.
   * @param owner Which set, as `kExpected` names it.
   * @return The set; `nullptr` for `Owner::kFrame`, whose routes no set has.
   */
  [[nodiscard]] const Routes *SetOf(Owner owner) const {
    switch (owner) {
      case Owner::kFrame:
        return nullptr;
      case Owner::kMachine:
        return &rig.machine;
      case Owner::kEmulator:
        return &emulator_routes;
      case Owner::kCatalog:
        return &catalog;
      case Owner::kSystem:
        return &system;
      case Owner::kTest:
        return &test_routes;
      case Owner::kElsewhere:
        return &elsewhere;
    }
    return nullptr;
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

/** @brief Exercise production authorization, validation and conditional dispatch. */
void TestCockpit() {
  CatalogRig rig(Build::kRelease);
  constexpr auto path = "/api/cockpit";
  constexpr auto post = "/api/cockpit/action";
  auto &channel = prvsly::cockpit::channel;
  channel.Publish();
  const auto revision = channel.Read().revision;
  const auto body = R"({"action":"open","revision":)" + std::to_string(revision) + "}";
  auto request = RigPost(post, body, rig.session);
  auto foreign = request;
  foreign.origin = "http://attacker.example";
  Check(rig.Send(foreign).reply.status == 403 && rig.Send(RigGet(path)).reply.status == 403 &&
        rig.Send(RigPost(post, body, {})).reply.status == 403, kName, "session and Origin enforced");
  prvsly::SetUtcpOpen(false);
  Check(rig.Get(path).reply.status == 403 && rig.Send(request).reply.status == 403, kName, "switch protects both routes");
  prvsly::SetUtcpOpen(true);
  for (const auto invalid : {R"({"action":"create","revision":2})", R"({"action":"open","password":"secret","revision":2})",
                             R"({"action":"key","revision":2})", R"({"action":"open","revision":-1})",
                             R"({"action":"open","revision":2,"revision":2})", R"({"action":"open"})"}) {
    Check(rig.Send(RigPost(post, invalid, rig.session)).reply.status == 400, kName, "unrecognized or sensitive input rejected");
  }
  Check(rig.Send(request).reply.status == 200 && rig.Send(request).reply.status == 409, kName, "pending operation reserved");
  Check(channel.Take() == prvsly::cockpit::Action::Open, kName, "real emulator mailbox");
  channel.Publish({.open = true, .panel = "eMMC-Memory", .focus = "cancel", .dialog = "emmc"});
  const auto state = rig.Get(path);
  CheckJsonHeaders(state);
  Check(prvsly::admin::TextOf(state.reply.body, "focus") == "cancel" &&
        prvsly::admin::TextOf(state.reply.body, "panel") == "eMMC-Memory" && rig.Send(request).reply.status == 409,
        kName, "published state and stale replay");
  channel.Publish();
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
  // The setting itself stays on (`prvsly_setting_text()` below), so only the switch closes the routes.
  prvsly::SetUtcpOpen(false);
  Check(rig.Get(kUtcpPath).reply.status == 403, kName, "utcp=0 closes UTCP discovery");
  Check(rig.Get(kOpenApiPath).reply.status == 403, kName, "utcp=0 closes OpenAPI discovery");
  Check(rig.Get("/api/health").reply.status == 200, kName, "utcp=0 leaves the existing admin available");
  Check(rig.rig.machine.AccessOf(prvsly::http::Method::kGet, "/api/status") == prvsly::admin::RouteAccess::kSession, kName,
        "utcp=0 does not change existing route access");
}

/**
 * @brief Checks the UTCP document of one build: every operation of the build with its real access and dispatch, and none other.
 * @param build The build.
 */
void CheckUtcpCatalogOf(Build build) {
  CatalogRig rig(build);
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
  Check(tools && tools->GetKind() == prvsly::json::Kind::kArray && tools->Size() == ToolCountIn(build), kName, "every tool of the build is present, and no other");
  for (const ExpectedTool &expected : kExpected) {
    const std::optional<prvsly::json::Value> tool = tools ? FindTool(*tools, expected.name) : std::nullopt;
    if (!InBuild(expected, build)) {
      Check(!tool.has_value(), kName, "a release lists none of the test loop's tools");
      continue;
    }
    Check(tool.has_value(), kName, "an approved tool of the build is discoverable");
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
    if (const Routes *set = rig.SetOf(expected.owner)) {
      Check(set->AccessOf(expected.method, expected.path) == expected.access, kName, "the set the table names has the tool's route, with the access it advertises");
    }
  }
  CheckNoExcludedContent(sent.reply.body, rig.session);
}

/** @brief The UTCP document of a release and of a test build. */
void TestUtcpCatalog() {
  for (const Build build : kBuilds) {
    CheckUtcpCatalogOf(build);
  }
}

/**
 * @brief Whether an answer is the frame's for a route nobody has.
 * @param sent The answer.
 * @return `true` for `404` with `kReasonNotFound`; `false` for any other, also a `404` a set gives with a reason of its own.
 */
bool NobodyHas(const RigSent &sent) { return sent.reply.status == 404 && prvsly::admin::TextOf(sent.reply.body, "reason") == prvsly::admin::kReasonNotFound; }

/** @brief Each build lists only operations its frame serves. The test loop's routes answer in a test build and are missing in a release. */
void TestDiscoveryMatchesTheBuild() {
  for (const Build build : kBuilds) {
    CatalogRig rig(build);
    const RigSent sent = rig.Get(kUtcpPath);
    prvsly::json::DocumentOf<8192> document;
    Check(document.Parse(sent.reply.body), kName, "the UTCP manual of each build is valid JSON");
    const std::optional<prvsly::json::Value> tools = document.Root().Member("tools");
    for (std::size_t index = 0; tools && index < tools->Size(); ++index) {
      const std::optional<prvsly::json::Value> call = Member(tools->At(index), "tool_call_template");
      const std::string url = TextOf(Member(call, "url"));
      const std::string_view path = std::string_view(url).substr(std::min(url.size(), kOriginPlaceholder.size()));
      const Method method = TextOf(Member(call, "http_method")) == prvsly::http::MethodName(Method::kPost) ? Method::kPost : Method::kGet;
      Check(url.starts_with(kOriginPlaceholder) && rig.rig.frame->Serves(method, path), kName, "every tool a build lists is a route its frame serves");
    }
    for (const ExpectedTool &expected : kExpected) {
      if (expected.owner != Owner::kTest) {
        continue;
      }
      const RigSent answered = expected.method == Method::kPost ? rig.Send(RigPost(expected.path, {}, rig.session)) : rig.Get(expected.path);
      Check(NobodyHas(answered) == !InBuild(expected, build), kName, "a test loop's route answers in a test build, and in a release it is a route nobody has");
      Check(rig.rig.frame->Serves(expected.method, expected.path) == InBuild(expected, build), kName, "and the frame says so");
    }
  }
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
  const std::optional<prvsly::json::Value> choice = tools ? FindTool(*tools, "set_updates") : std::nullopt;
  const std::optional<prvsly::json::Value> choice_body = Member(Member(choice, "inputs"), "properties").value_or(prvsly::json::Value(document, 0)).Member("body");
  const std::optional<prvsly::json::Value> choice_properties = Member(choice_body, "properties");
  Check(choice_properties && choice_properties->Size() == 1 && TextOf(Member(Member(choice_properties, "automatic"), "type")) == "boolean" && Contains(Member(choice_body, "required"), "automatic"),
        kName, "the choice to look on its own is one required boolean, as the route reads it");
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
  const std::optional<prvsly::json::Value> hold = tools ? FindTool(*tools, "hold_card") : std::nullopt;
  const std::optional<prvsly::json::Value> hold_ms = Member(Member(Member(hold, "inputs"), "properties"), "ms");
  const std::string longest_hold = std::to_string(prvsly::admin::kCardHoldMsMax);
  Check(TextOf(Member(hold_ms, "description")) == "The milliseconds the emulator's core holds the card, from " + std::to_string(prvsly::admin::kCardHoldMsMin) + " to " + longest_hold + ".", kName,
        "the card hold's description names the range the route has");
  Check(TextOf(Member(hold_ms, "type")) == "string" && TextOf(Member(hold_ms, "pattern")) == "^[0-9]{1," + std::to_string(longest_hold.size()) + "}$" &&
            Member(hold_ms, "maxLength").value_or(prvsly::json::Value(document, 0)).Integer() == static_cast<std::int64_t>(longest_hold.size()) &&
            Contains(Member(Member(hold, "inputs"), "required"), "ms"),
        kName, "the card hold is a required query argument of as many digits as the longest hold has");
  const std::optional<prvsly::json::Value> log_hold = tools ? FindTool(*tools, "hold_log") : std::nullopt;
  const std::optional<prvsly::json::Value> log_hold_ms = Member(Member(Member(log_hold, "inputs"), "properties"), "ms");
  const std::string longest_log_hold = std::to_string(prvsly::admin::kLogHoldMsMax);
  Check(TextOf(Member(log_hold_ms, "description")) == "The milliseconds the log writer waits before its next piece of the log file, from " + std::to_string(prvsly::admin::kLogHoldMsMin) + " to " +
                                                          longest_log_hold + ".",
        kName, "the log hold's description names the range the route has");
  Check(TextOf(Member(log_hold_ms, "type")) == "string" && TextOf(Member(log_hold_ms, "pattern")) == "^[0-9]{1," + std::to_string(longest_log_hold.size()) + "}$" &&
            Member(log_hold_ms, "maxLength").value_or(prvsly::json::Value(document, 0)).Integer() == static_cast<std::int64_t>(longest_log_hold.size()) &&
            Contains(Member(Member(log_hold, "inputs"), "required"), "ms"),
        kName, "the log hold is a required query argument of as many digits as the longest hold has");
  const std::optional<prvsly::json::Value> admin_hold = tools ? FindTool(*tools, "hold_admin") : std::nullopt;
  const std::optional<prvsly::json::Value> admin_hold_ms = Member(Member(Member(admin_hold, "inputs"), "properties"), "ms");
  const std::string longest_admin_hold = std::to_string(prvsly::admin::kAdminHoldMsMax);
  Check(TextOf(Member(admin_hold_ms, "description")) == "The milliseconds the admin holds its own task before it answers, from " + std::to_string(prvsly::admin::kAdminHoldMsMin) + " to " +
                                                            longest_admin_hold + ".",
        kName, "the admin hold's description names the range the route has");
  Check(TextOf(Member(admin_hold_ms, "type")) == "string" && TextOf(Member(admin_hold_ms, "pattern")) == "^[0-9]{1," + std::to_string(longest_admin_hold.size()) + "}$" &&
            Member(admin_hold_ms, "maxLength").value_or(prvsly::json::Value(document, 0)).Integer() == static_cast<std::int64_t>(longest_admin_hold.size()) &&
            Contains(Member(Member(admin_hold, "inputs"), "required"), "ms"),
        kName, "the admin hold is a required query argument of as many digits as the longest hold has");
  const std::optional<prvsly::json::Value> restart = tools ? FindTool(*tools, "restart_next") : std::nullopt;
  const std::optional<prvsly::json::Value> restart_inputs = Member(restart, "inputs");
  Check(Member(restart_inputs, "properties") && Member(restart_inputs, "properties")->Size() == 0, kName, "a no-argument action accepts no properties");
  Check(!Member(Member(restart, "tool_call_template"), "body_field"), kName, "a no-argument action sends no body");
}

/**
 * @brief Checks the OpenAPI document of one build: the same operations, request bodies and cookie boundary as its UTCP document.
 * @param build The build.
 */
void CheckOpenApiCatalogOf(Build build) {
  CatalogRig rig(build);
  std::array<char, 131072> probe{};
  prvsly::json::Writer writer(probe);
  prvsly::admin::WriteOpenApi(writer, *rig.rig.frame);
  Check(!writer.Failed(), kName, "the OpenAPI writer succeeds with a large destination");
  const RigSent sent = rig.Get(kOpenApiPath);
  CheckJsonHeaders(sent);
  Check(sent.reply.body.size() > prvsly::admin::kAnswerBodyBytesMax, kName, "the complete OpenAPI document uses a kept body");
  Check(sent.reply.body.find(R"("openapi":"3.1.0")") != std::string::npos, kName, "OpenAPI 3.1 is declared");
  Check(sent.reply.body.find(R"("servers":[{"url":"${PRVSLY_ADMIN_ORIGIN}"}])") != std::string::npos, kName, "the OpenAPI server uses the origin placeholder");
  Check(sent.reply.body.find(R"("previously_session":{"type":"apiKey","in":"cookie","name":"previously_session"})") != std::string::npos, kName,
        "the OpenAPI cookie scheme is present");
  for (const ExpectedTool &expected : kExpected) {
    const std::string method(expected.method == Method::kGet ? "get" : "post");
    const std::string operation = "\"" + std::string(expected.path) + "\":{\"" + method + "\":{";
    const bool named = sent.reply.body.find("\"operationId\":\"" + std::string(expected.name) + "\"") != std::string::npos;
    if (!InBuild(expected, build)) {
      Check(!named && sent.reply.body.find(operation) == std::string::npos, kName, "a release describes none of the test loop's operations");
      continue;
    }
    Check(sent.reply.body.find(operation) != std::string::npos, kName, "OpenAPI and UTCP share an operation");
    Check(named, kName, "the OpenAPI operation keeps the catalog name");
    const std::string security = expected.access == RouteAccess::kSession ? R"("security":[{"previously_session":[]}])" : R"("security":[])";
    Check(sent.reply.body.find(security) != std::string::npos, kName, "the OpenAPI operation keeps its access level");
  }
  Check(CountOccurrences(sent.reply.body, kOpenApiOriginParameter) == PostCountIn(build), kName, "every OpenAPI POST of the build requires the admin Origin header");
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

/** @brief The OpenAPI document of a release and of a test build. */
void TestOpenApiCatalog() {
  for (const Build build : kBuilds) {
    CheckOpenApiCatalogOf(build);
  }
}

}  // namespace

/**
 * @brief Stands in for the settings the Cockpit rewrites on the emulator's
 *        core: `utcp` stays on whatever the switch says, so a route that read
 *        the setting instead of `prvsly::UtcpOpen()` would answer while the
 *        switch is closed.
 *
 * @param name The setting key.
 * @param fallback The fallback.
 * @return `PRVSLY_SWITCH_ON` for `utcp`; @p fallback for every other key.
 */
extern "C" const char *prvsly_setting_text(const char *name, const char *fallback) {
  return std::string_view{name} == PRVSLY_SETTING_UTCP ? PRVSLY_SWITCH_ON : fallback;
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
  TestCockpit();
  TestAccessAndAvailability();
  TestUtcpCatalog();
  TestDiscoveryMatchesTheBuild();
  TestInputSchemas();
  TestOpenApiCatalog();
  return prvsly::test::Finish();
}
