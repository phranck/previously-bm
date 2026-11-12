/**
 * @file system_routes_test.cpp
 * @brief Tests the authenticated native system and Previous routes through the frame.
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "core/next/next_images.hpp"
#include "core/settings/settings.h"

#include <configuration.h>
#include "host/settings.h"
#include "emulator/previous/machine/next_machine.h"
#include "emulator/previous/machine/next_settings.hpp"
#include "emulator/previous/machine/state.hpp"
#include "interface/admin-emulator/fixed_emulator.hpp"
#include "interface/admin-frame/fixed_platform.hpp"
#include "interface/admin-frame/frame_rig.hpp"
#include "interface/admin-utcp/json_response.hpp"
#include "interface/admin-utcp/system_routes.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::admin::CookieOf;
using prvsly::admin::FixedEmulator;
using prvsly::admin::FixedPlatform;
using prvsly::admin::Rig;
using prvsly::admin::RigGet;
using prvsly::admin::RigPost;
using prvsly::admin::RigRequest;
using prvsly::admin::RigSent;
using prvsly::admin::SendThrough;
using prvsly::admin::SystemRoutes;
using prvsly::test::Check;

/// The suite's name in every check.
constexpr const char *kName = "system routes";
/// The recovery image the start-from route puts into the first SCSI target.
constexpr std::string_view kDiskImage = "/disks/nextstep-3.3.img";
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
/// The machine's time of the published speed reading: `2000000` microseconds.
constexpr std::uint64_t kReadingMicroseconds = 2000000;
/// The m68k's cycles in it: `66000000`.
constexpr std::uint64_t kM68kCycles = 66000000;
/// The i860's cycles in it where a board is active: `21000000`.
constexpr std::uint64_t kI860Cycles = 21000000;
/// Both clocks in it: `33` MHz.
constexpr int kMegahertz = 33;

/**
 * @brief A platform whose test-build flag can be changed.
 */
class TestPlatform final : public prvsly::admin::Platform {
public:
  /**
   * @brief Sets whether the machine is a test build.
   *
   * @param test_build The flag.
   */
  void SetTestBuild(bool test_build) { m_TestBuild = test_build; }

  /**
   * @brief Delegates the hostname.
   * @return The fixed hostname.
   */
  [[nodiscard]] std::string_view Hostname() const override { return m_Base.Hostname(); }

  /**
   * @brief Delegates the version.
   * @return The fixed version.
   */
  [[nodiscard]] std::string_view Version() const override { return m_Base.Version(); }

  /**
   * @brief Delegates the configuration path.
   * @return The fixed path.
   */
  [[nodiscard]] std::string_view ConfigPath() const override { return m_Base.ConfigPath(); }

  /**
   * @brief Delegates whether the configuration can be read.
   * @return The fixed answer.
   */
  [[nodiscard]] bool ConfigReadable() const override { return m_Base.ConfigReadable(); }

  /**
   * @brief Delegates random-byte generation.
   *
   * @param out The destination.
   * @return Whether it succeeded.
   */
  [[nodiscard]] bool FillRandom(std::span<std::uint8_t> out) override { return m_Base.FillRandom(out); }

  /**
   * @brief Delegates power actions.
   *
   * @param action The requested action.
   */
  void Power(prvsly::admin::PowerAction action) override { m_Base.Power(action); }

  /**
   * @brief Returns the fixed facts with the test-build flag changed.
   * @return The facts.
   */
  [[nodiscard]] prvsly::admin::MachineFacts Facts() const override {
    prvsly::admin::MachineFacts facts = m_Base.Facts();
    facts.test_build = m_TestBuild;
    return facts;
  }

private:
  FixedPlatform m_Base;       ///< The delegated implementation.
  bool m_TestBuild = true;    ///< Whether this is a test build; `true` by default.
};

/**
 * @brief One drive request the Previous mock received.
 */
struct DriveCall {
  unsigned slot = 0;                 ///< The SCSI target.
  int device = 0;                    ///< The `PRVSLY_DRIVE_*` kind.
  std::string path;                  ///< The image path, empty for an ejected drive.
  int write_protected = 0;           ///< The requested protection or `PRVSLY_DRIVE_KEEP_PROTECTION`.
};

/// One connection change of an optical or floppy drive.
struct ConnectionCall {
  unsigned slot = 0;  ///< The drive's place in the drive list.
  int connected = 0;  ///< Whether the drive is connected.
};

/// One ejected drive.
struct EjectCall {
  unsigned slot = 0;  ///< The drive's place in the drive list.
};

/// One blank floppy creation request.
struct BlankFloppyCall {
  unsigned bytes = 0;           ///< The requested image size.
  int write_protected = 0;      ///< Whether the inserted image is protected.
};

/**
 * @brief The requests the Previous mocks received and the state they report.
 */
struct RequestLog {
  std::vector<std::string> start_from;             ///< Every requested start-from path.
  std::vector<DriveCall> drives;                   ///< Every requested drive change.
  std::vector<ConnectionCall> connections;         ///< Every requested optical or floppy connection change.
  std::vector<EjectCall> ejects;                   ///< Every requested drive eject.
  std::vector<BlankFloppyCall> blank_floppies;     ///< Every requested blank floppy.
  unsigned restarts = 0;                           ///< How often the NeXT was asked to restart.
  unsigned switch_offs = 0;                        ///< How often the NeXT was asked to switch off.
  bool pending = false;                            ///< What `prvsly_next_pending_requests()` returns.
  bool accept_drive = true;                        ///< Whether `prvsly_next_request_drive()` accepts a request.
  std::optional<prvsly::machine::NextSettings> dimension;  ///< The settings the dimension action last composed.
  prvsly::machine::AfterSettings after = prvsly::machine::AfterSettings::Nothing;  ///< What that action closed with.
};

/// The request log shared by the C mocks.
RequestLog s_Requests;
/// Whether the `utcp` setting is on; `true` by default.
bool s_UtcpEnabled = true;
/// The dimension settings used by the state mocks.
bool s_DimensionConfigured = false;
bool s_DimensionPresent = true;
bool s_DimensionVideoEnabled = true;
std::uint32_t s_DimensionVram = 0;

/**
 * @brief The image path used by the test drive.
 * @return The path.
 */
prvsly::next::ImagePath DiskImage() {
  prvsly::next::ImagePath path;
  Check(path.Set(kDiskImage), kName, "the test image fits the path buffer");
  return path;
}

/**
 * @brief Drives with the test disk in the first target.
 * @return The test drives.
 */
prvsly::machine::Drives DrivesWithDisk() {
  prvsly::machine::Drives drives{};
  drives.at(0) = {.device = prvsly::next::ScsiDevice::HardDisk, .inserted = true, .image = DiskImage()};
  /// The length of each long file name, which keeps every path within `next::ImagePath` and makes the state larger than the inline answer buffer.
  constexpr std::size_t kLongNameBytes = 600;
  prvsly::next::ImagePath second_image;
  Check(second_image.Set("/disks/" + std::string(kLongNameBytes, 'x') + ".img"), kName, "the second test image fits the path buffer");
  drives.at(1) = {.device = prvsly::next::ScsiDevice::HardDisk, .inserted = true, .image = second_image};
  prvsly::next::ImagePath third_image;
  Check(third_image.Set("/disks/" + std::string(kLongNameBytes, 'y') + ".img"), kName, "the third test image fits the path buffer");
  drives.at(2) = {.device = prvsly::next::ScsiDevice::HardDisk, .inserted = true, .image = third_image};
  return drives;
}

/**
 * @brief Clears the request log and restores the settings used by most tests.
 */
void ResetRequests() {
  s_Requests = {};
  s_UtcpEnabled = true;
  s_DimensionConfigured = false;
  s_DimensionPresent = true;
  s_DimensionVideoEnabled = true;
  ConfigureParams = CNF_PARAMS{};
  prvsly::machine::SetDialog(prvsly::machine::Dialog::None);
  prvsly::machine::SetMenuShown(false);
}

/**
 * @brief The frame with native system routes and a signed-in session.
 */
struct SystemRig {
  Rig rig;                                      ///< The frame.
  TestPlatform platform;                        ///< The machine's changeable test-build flag.
  FixedEmulator emulator;                       ///< The NeXT.
  SystemRoutes routes{platform, emulator};      ///< The routes under test.
  std::string session;                          ///< A signed-in session.

  /**
   * @brief Creates the routes and session.
   */
  SystemRig() {
    ResetRequests();
    rig.route_sets.at(0) = &routes;
    session = CookieOf(rig.OpenSession());
  }

  /**
   * @brief Sends a request and makes a kept body readable.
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

  /**
   * @brief Sends a signed-in POST from the admin's own page.
   *
   * @param path The route.
   *
   * @param body The JSON body, empty by default.
   * @return The answer.
   */
  RigSent Post(std::string_view path, std::string_view body = {}) { return Send(RigPost(path, body, session)); }

  /**
   * @brief Sends a POST without a session.
   *
   * @param path The route.
   * @return The answer.
   */
  RigSent PostUnsigned(std::string_view path) { return Send(RigPost(path)); }
};

/**
 * @brief Every new operation requires a session before any state or action.
 */
void TestASessionIsRequired() {
  SystemRig rig;
  Check(rig.Send(RigGet(kStatePath)).reply.status == 403, kName, "an unsigned state request is refused");
  for (const std::string_view path : {kStartPath, kDrivePath, kConnectionPath, kEjectPath, kBlankFloppyPath, kRestartPath, kSwitchOffPath}) {
    Check(rig.PostUnsigned(path).reply.status == 403, kName, "an unsigned action is refused");
  }
  Check(s_Requests.start_from.empty() && s_Requests.drives.empty() && s_Requests.connections.empty() && s_Requests.ejects.empty() && s_Requests.blank_floppies.empty() &&
            s_Requests.restarts == 0 && s_Requests.switch_offs == 0,
        kName, "no refused request reaches Previous");
  Check(rig.routes.AccessOf(prvsly::http::Method::kPost, "/api/mcp") == prvsly::admin::RouteAccess::kNone, kName, "MCP is not offered");
}

/**
 * @brief The state is direct JSON with real dialog, requests, start device and every drive.
 */
void TestSystemState() {
  SystemRig rig;
  prvsly::machine::SetDialog(prvsly::machine::Dialog::NoStartDiskScsi);
  s_Requests.pending = true;
  const RigSent state = rig.Get(kStatePath);
  Check(state.reply.status == 200, kName, "the state is served");
  Check(state.reply.HeadHas("Content-Type: application/json; charset=utf-8") && state.reply.HeadHas("Cache-Control: no-store"), kName,
        "the state is JSON and cannot be cached");
  Check(state.reply.body.find("no_start_disk_scsi") != std::string::npos, kName, "the dialog is structured, not inferred from pixels");
  Check(state.reply.body.find("nextstep-3.3.img") != std::string::npos, kName, "and the drive image is present");
  Check(state.reply.body.find(R"("pending_requests":true)") != std::string::npos, kName, "and a pending request is visible");
  Check(state.reply.body.find("Test Machine") != std::string::npos && state.reply.body.find("abc1234") != std::string::npos, kName,
        "kernel facts are included");
  Check(state.reply.body.find("SCSI Disk") != std::string::npos, kName, "the selected start device is named");
  Check(state.reply.body.find("jsonrpc") == std::string::npos && state.reply.body.find("structuredContent") == std::string::npos, kName,
        "there is no second protocol envelope");
  Check(state.reply.body.find(rig.session) == std::string::npos && state.reply.body.find("secret password") == std::string::npos, kName,
        "the state contains no session or password");
  Check(state.reply.body.size() > prvsly::admin::kAnswerBodyBytesMax, kName, "the complete state uses a kept JSON body");
  Check(rig.Get(std::string(kStatePath) + "?unexpected=1").reply.status == 400, kName, "unexpected state input is refused");
}

/**
 * @brief The display state names both slot decisions and the board's actual presence and video state.
 */
void TestDisplayState() {
  SystemRig rig;
  ConfigureParams.Screen.nSingleModeSlot = 2;
  ConfigureParams.Dimension.nConsoleSlot = 2;
  s_DimensionConfigured = true;
  RigSent state = rig.Get(kStatePath);
  Check(state.reply.body.find(R"("mode":0)") != std::string::npos && state.reply.body.find(R"("single_mode_slot":2)") != std::string::npos &&
            state.reply.body.find(R"("console_slot":2)") != std::string::npos,
        kName, "single and console slots are reported independently");
  Check(state.reply.body.find(R"("dimension_configured":true)") != std::string::npos && state.reply.body.find(R"("dimension_present":true)") != std::string::npos &&
            state.reply.body.find(R"("dimension_video_enabled":true)") != std::string::npos,
        kName, "a configured board with VRAM and enabled video is structured");
  s_DimensionVideoEnabled = false;
  state = rig.Get(kStatePath);
  Check(state.reply.body.find(R"("dimension_video_enabled":false)") != std::string::npos, kName, "a disabled dimension video is structured without a screenshot");
}

/**
 * @brief The text a clock's counter is written as.
 *
 * @param cycles The cycles.
 * @return `{"cycles":N,"megahertz":M}` with @p cycles and `kMegahertz`.
 */
std::string ClockText(std::uint64_t cycles) {
  return R"({"cycles":)" + std::to_string(cycles) + R"(,"megahertz":)" + std::to_string(kMegahertz) + "}";
}

/**
 * @brief The state gives the latest speed reading, `null` for the i860 without a board, and whether the F12 menu shows.
 */
void TestSpeedAndMenu() {
  SystemRig rig;
  Check(rig.Get(kStatePath).reply.body.find(R"("speed":null,"menu":false)") != std::string::npos, kName,
        "before the emulator's first tick the state has no speed reading, and no menu shows");
  const std::string time = R"("speed":{"uptime_microseconds":)" + std::to_string(kReadingMicroseconds);
  prvsly::machine::PublishSpeed({.uptime_microseconds = kReadingMicroseconds,
                                 .m68k_cycles = kM68kCycles,
                                 .m68k_megahertz = kMegahertz,
                                 .i860_cycles = std::nullopt,
                                 .i860_megahertz = kMegahertz});
  Check(rig.Get(kStatePath).reply.body.find(time + R"(,"m68k":)" + ClockText(kM68kCycles) + R"(,"i860":null})") != std::string::npos, kName,
        "a reading without a NeXTdimension gives the m68k's counter and null for the i860");
  prvsly::machine::PublishSpeed({.uptime_microseconds = kReadingMicroseconds,
                                 .m68k_cycles = kM68kCycles,
                                 .m68k_megahertz = kMegahertz,
                                 .i860_cycles = kI860Cycles,
                                 .i860_megahertz = kMegahertz});
  Check(rig.Get(kStatePath).reply.body.find(time + R"(,"m68k":)" + ClockText(kM68kCycles) + R"(,"i860":)" + ClockText(kI860Cycles) + "}") !=
            std::string::npos,
        kName, "a reading with one gives the i860's counter and clock as well");
  prvsly::machine::SetMenuShown(true);
  Check(rig.Get(kStatePath).reply.body.find(R"("menu":true)") != std::string::npos, kName, "the F12 menu that shows is structured");
  prvsly::machine::SetMenuShown(false);
  Check(rig.Get(kStatePath).reply.body.find(R"("menu":false)") != std::string::npos, kName, "and so is the menu once it closed");
}

/**
 * @brief start_from_disk uses the existing request and reports acceptance, never a Workspace.
 */
void TestStartFromDisk() {
  SystemRig rig;
  const RigSent accepted = rig.Post(kStartPath);
  Check(accepted.reply.status == 200 && prvsly::admin::TrueIn(accepted.reply.body, "accepted"), kName, "start_from_disk is accepted");
  Check(s_Requests.start_from.size() == 1 && s_Requests.start_from.front() == kDiskImage, kName, "the existing start-from action gets the test image once");
  Check(accepted.reply.body.find("workspace") == std::string::npos, kName, "acceptance never claims the Workspace");
  const RigSent busy = rig.Post(kStartPath);
  Check(!prvsly::admin::TrueIn(busy.reply.body, "accepted") && prvsly::admin::TextOf(busy.reply.body, "reason") == "previous_busy", kName,
        "a pending request makes recovery report busy");
  Check(s_Requests.start_from.size() == 1, kName, "and does not queue another recovery");
}

/**
 * @brief set_drive validates and forwards existing SCSI drive requests.
 */
void TestSetDrive() {
  SystemRig rig;
  const RigSent accepted = rig.Post(kDrivePath, R"({"slot":2,"device":"hard_disk","path":"/disks/work.img","write_protected":false})");
  Check(prvsly::admin::TrueIn(accepted.reply.body, "accepted"), kName, "a valid drive request is accepted");
  Check(s_Requests.drives.size() == 1 && s_Requests.drives.front().slot == 2 && s_Requests.drives.front().device == PRVSLY_DRIVE_HARD_DISK &&
            s_Requests.drives.front().path == "/disks/work.img" && s_Requests.drives.front().write_protected == 0,
        kName, "the existing drive action receives every value");
  const RigSent state = rig.Get(kStatePath);
  Check(state.reply.body.find(R"("pending_requests":true)") != std::string::npos, kName, "an accepted drive request is visible as pending");
  s_Requests.pending = false;
  const RigSent ejected = rig.Post(kDrivePath, R"({"slot":2,"device":"none","path":""})");
  Check(prvsly::admin::TrueIn(ejected.reply.body, "accepted"), kName, "an empty path ejects a drive");
  Check(s_Requests.drives.size() == 2 && s_Requests.drives.at(1).device == PRVSLY_DRIVE_NONE &&
            s_Requests.drives.at(1).write_protected == PRVSLY_DRIVE_KEEP_PROTECTION,
        kName, "ejection preserves write protection");
}

/**
 * @brief Invalid drive values and a busy Previous are refused without reaching the request.
 */
void TestSetDriveRefusals() {
  SystemRig rig;
  Check(rig.Post(kDrivePath, R"({"slot":0,"device":"hard_disk","path":"/etc/passwd"})").reply.status == 400, kName, "a path outside /disks is invalid");
  Check(rig.Post(kDrivePath, R"({"slot":0,"device":"cd_rom","path":"/disks/work.img"})").reply.status == 400, kName,
        "an image that does not match the drive is invalid");
  Check(rig.Post(kDrivePath, R"({"slot":0,"device":"none","path":"","owner":"anyone"})").reply.status == 400, kName, "an unknown argument is invalid");
  Check(rig.Post(kDrivePath, R"({"slot":0,"device":"none","path":"","slot":1})").reply.status == 400, kName, "a duplicate argument is invalid");
  Check(rig.Post(kDrivePath, "not json").reply.status == 400, kName, "malformed JSON is invalid");
  Check(rig.Post(std::string(kDrivePath) + "?unexpected=1", R"({"slot":0,"device":"none","path":""})").reply.status == 400, kName,
        "a drive change takes no query");
  Check(s_Requests.drives.empty(), kName, "invalid requests never reach Previous");
  s_Requests.pending = true;
  const RigSent busy = rig.Post(kDrivePath, R"({"slot":0,"device":"none","path":""})");
  Check(!prvsly::admin::TrueIn(busy.reply.body, "accepted") && s_Requests.drives.empty(), kName, "a pending request makes a drive change report busy");
}

/**
 * @brief Optical and floppy connections and every drive eject are native actions.
 */
void TestDriveConnectionAndEject() {
  SystemRig rig;
  const RigSent disconnected = rig.Post(kConnectionPath, R"({"slot":7,"connected":false})");
  Check(prvsly::admin::TrueIn(disconnected.reply.body, "accepted"), kName, "an optical drive disconnects");
  Check(s_Requests.connections.size() == 1 && s_Requests.connections.front().slot == 7 && s_Requests.connections.front().connected == 0,
        kName, "the connection request reaches the optical drive");
  s_Requests.pending = false;
  const RigSent connected = rig.Post(kConnectionPath, R"({"slot":9,"connected":true})");
  Check(prvsly::admin::TrueIn(connected.reply.body, "accepted"), kName, "a floppy drive reconnects");
  Check(s_Requests.connections.size() == 2 && s_Requests.connections.at(1).slot == 9 && s_Requests.connections.at(1).connected == 1,
        kName, "the connection request reaches the floppy drive");
  s_Requests.pending = false;
  const RigSent ejected = rig.Post(kEjectPath, R"({"slot":7})");
  Check(prvsly::admin::TrueIn(ejected.reply.body, "accepted"), kName, "an optical drive ejects");
  Check(s_Requests.ejects.size() == 1 && s_Requests.ejects.front().slot == 7, kName, "the eject request reaches the optical drive");
  s_Requests.pending = false;
  const RigSent floppy_eject = rig.Post(kEjectPath, R"({"slot":9})");
  Check(prvsly::admin::TrueIn(floppy_eject.reply.body, "accepted"), kName, "a floppy drive ejects");
  Check(s_Requests.ejects.size() == 2 && s_Requests.ejects.at(1).slot == 9, kName, "the eject request reaches the floppy drive");
  s_Requests.pending = false;
  const RigSent scsi_eject = rig.Post(kEjectPath, R"({"slot":0})");
  Check(prvsly::admin::TrueIn(scsi_eject.reply.body, "accepted") && s_Requests.ejects.size() == 3 && s_Requests.ejects.at(2).slot == 0, kName,
        "a SCSI drive ejects through the same native action");
  Check(rig.Post(kConnectionPath, R"({"slot":6,"connected":false})").reply.status == 400, kName, "a SCSI slot has no connection action");
  Check(rig.Post(kConnectionPath, R"({"slot":10,"connected":false})").reply.status == 400, kName, "an out-of-range slot is refused");
  Check(rig.Post(kConnectionPath, R"({"slot":7})").reply.status == 400, kName, "a missing connection flag is refused");
  Check(rig.Post(kConnectionPath, R"({"connected":true})").reply.status == 400, kName, "a missing connection slot is refused");
  Check(rig.Post(kConnectionPath, R"({"slot":7,"connected":"yes"})").reply.status == 400, kName, "a non-boolean connection is refused");
  Check(rig.Post(kConnectionPath, R"({"slot":7,"connected":true,"path":"/disks/disc.od"})").reply.status == 400, kName,
        "an unknown connection property is refused");
  Check(rig.Post(std::string(kConnectionPath) + "?unexpected=1", R"({"slot":7,"connected":true})").reply.status == 400, kName,
        "a connection change takes no query");
  Check(rig.Post(kEjectPath, R"({"slot":-1})").reply.status == 400, kName, "a negative eject slot is refused");
  Check(rig.Post(kEjectPath, R"({"slot":10})").reply.status == 400, kName, "an out-of-range eject is refused");
  Check(rig.Post(kEjectPath, R"({})").reply.status == 400, kName, "a missing eject slot is refused");
  Check(rig.Post(kEjectPath, R"({"slot":7,"connected":true})").reply.status == 400, kName, "an unknown eject property is refused");
  Check(rig.Post(std::string(kEjectPath) + "?unexpected=1", R"({"slot":7})").reply.status == 400, kName, "an eject takes no query");
  Check(s_Requests.connections.size() == 2 && s_Requests.ejects.size() == 3, kName, "invalid actions never reach Previous");
  const RigSent busy_connection = rig.Post(kConnectionPath, R"({"slot":7,"connected":false})");
  const RigSent busy_eject = rig.Post(kEjectPath, R"({"slot":7})");
  Check(!prvsly::admin::TrueIn(busy_connection.reply.body, "accepted") && prvsly::admin::TextOf(busy_connection.reply.body, "reason") == "previous_busy" &&
            !prvsly::admin::TrueIn(busy_eject.reply.body, "accepted") && prvsly::admin::TextOf(busy_eject.reply.body, "reason") == "previous_busy",
        kName, "a pending request refuses both drive actions");
  Check(s_Requests.connections.size() == 2 && s_Requests.ejects.size() == 3, kName, "busy actions never reach Previous");
}

/**
 * @brief Blank floppies are created natively with a validated size and protection.
 */
void TestBlankFloppy() {
  SystemRig rig;
  const RigSent made = rig.Post(kBlankFloppyPath, R"({"bytes":"1474560","write_protected":true})");
  Check(prvsly::admin::TrueIn(made.reply.body, "accepted") && s_Requests.blank_floppies.size() == 1 &&
            s_Requests.blank_floppies.front().bytes == 1474560 && s_Requests.blank_floppies.front().write_protected == 1,
        kName, "a protected 1.44 MB blank floppy is accepted");
  s_Requests.pending = false;
  const RigSent writable = rig.Post(kBlankFloppyPath, R"({"bytes":"737280"})");
  Check(prvsly::admin::TrueIn(writable.reply.body, "accepted") && s_Requests.blank_floppies.size() == 2 &&
            s_Requests.blank_floppies.at(1).bytes == 737280 && s_Requests.blank_floppies.at(1).write_protected == 0,
        kName, "a writable 720 KB blank floppy is accepted by default");
  Check(rig.Post(kBlankFloppyPath, R"({"bytes":"1000000"})").reply.status == 400, kName, "an intermediate floppy size is refused");
  Check(rig.Post(kBlankFloppyPath, R"({"bytes":1474560})").reply.status == 400, kName, "a numeric floppy size is refused");
  Check(rig.Post(kBlankFloppyPath, R"({})").reply.status == 400, kName, "a missing floppy size is refused");
  Check(rig.Post(kBlankFloppyPath, R"({"bytes":"2949120","write_protected":"yes"})").reply.status == 400, kName,
        "a non-boolean blank protection is refused");
  Check(rig.Post(kBlankFloppyPath, R"({"bytes":"2949120","path":"/disks/blank.fd"})").reply.status == 400, kName,
        "an unknown blank floppy property is refused");
  Check(rig.Post(std::string(kBlankFloppyPath) + "?unexpected=1", R"({"bytes":"2949120"})").reply.status == 400, kName,
        "blank floppy creation takes no query");
  const RigSent busy = rig.Post(kBlankFloppyPath, R"({"bytes":"2949120"})");
  Check(!prvsly::admin::TrueIn(busy.reply.body, "accepted") && prvsly::admin::TextOf(busy.reply.body, "reason") == "previous_busy", kName,
        "a pending request refuses blank floppy creation");
  Check(s_Requests.blank_floppies.size() == 2, kName, "invalid and busy blank floppy requests never reach Previous");
}

/**
 * @brief Previous restart and immediate switch-off use their existing requests.
 */
void TestPreviousControls() {
  SystemRig rig;
  const RigSent restarted = rig.Post(kRestartPath);
  Check(prvsly::admin::TrueIn(restarted.reply.body, "accepted") && s_Requests.restarts == 1, kName, "restart_next reaches the existing request");
  Check(rig.Post(kRestartPath, "{}").reply.status == 400 && s_Requests.restarts == 1, kName, "a no-argument action rejects a body");
  Check(rig.Post(kSwitchOffPath, "{}").reply.status == 400 && s_Requests.switch_offs == 0, kName, "switch-off rejects a body before looking at the pending state");
  s_Requests.pending = false;
  const RigSent stopped = rig.Post(kSwitchOffPath);
  Check(prvsly::admin::TrueIn(stopped.reply.body, "accepted") && s_Requests.switch_offs == 1, kName, "switch_off_next reaches the existing request");
  const RigSent busy = rig.Post(kRestartPath);
  Check(!prvsly::admin::TrueIn(busy.reply.body, "accepted") && s_Requests.restarts == 1, kName, "a pending Previous request refuses another action");
  const RigSent busy_stop = rig.Post(kSwitchOffPath);
  Check(!prvsly::admin::TrueIn(busy_stop.reply.body, "accepted") && prvsly::admin::TextOf(busy_stop.reply.body, "reason") == "previous_busy" &&
            s_Requests.switch_offs == 1,
        kName, "a pending Previous request refuses another switch-off");
  s_Requests.pending = false;
  rig.emulator.SetRunning(false);
  const RigSent not_running = rig.Post(kSwitchOffPath);
  Check(!prvsly::admin::TrueIn(not_running.reply.body, "accepted") && prvsly::admin::TextOf(not_running.reply.body, "reason") == "next_not_running",
        kName, "switching off an off NeXT reports its state");
}

/**
 * @brief A kept JSON response goes out and reports exhausted bodies and a document that does not fit.
 */
void TestJsonResponse() {
  prvsly::admin::JsonBodies bodies;
  std::array<char, prvsly::admin::kAnswerBodyBytesMax> buffer{};
  std::string text;
  const auto write = [&](prvsly::json::Writer &body) {
    if (text.empty()) {
      body.Null();
    } else {
      body.String(text);
    }
  };
  prvsly::admin::Answer success{buffer};
  prvsly::admin::SendJson(success, bodies, write);
  const prvsly::admin::BodySource *source = success.Source();
  Check(success.Status() == 200 && source != nullptr, kName, "a complete response uses a kept body");
  if (source != nullptr) {
    source->Release();
  }
  std::array<prvsly::admin::JsonBody *, prvsly::admin::kJsonBodiesMax> held{};
  for (prvsly::admin::JsonBody *&body : held) {
    body = bodies.Take();
    Check(body != nullptr, kName, "a response body can be held");
    static_cast<void>(body->Begin());
  }
  prvsly::admin::Answer busy{buffer};
  prvsly::admin::SendJson(busy, bodies, write);
  Check(busy.Status() == 503 && busy.Reason() == prvsly::admin::kReasonBodiesBusy, kName, "no free response body reports busy");
  for (prvsly::admin::JsonBody *body : held) {
    body->Release();
  }
  text.assign(prvsly::admin::kJsonBodyBytesMax, 'x');
  prvsly::admin::Answer failed{buffer};
  prvsly::admin::SendJson(failed, bodies, write);
  Check(failed.Status() == 500 && failed.Reason() == prvsly::admin::kReasonServerError, kName, "a response that does not fit reports a server error");
  Check(bodies.Take() != nullptr, kName, "the failed response releases its body");
}

/**
 * @brief Transport and frame boundaries fail closed before any action.
 */
void TestTransportRefusals() {
  SystemRig rig;
  RigRequest origin = RigPost(kStartPath, {}, rig.session);
  origin.origin = "http://attacker.example";
  Check(rig.Send(origin).reply.status == 403, kName, "another Origin is refused");
  RigRequest host = RigPost(kStartPath, {}, rig.session);
  host.host = "attacker.example";
  Check(rig.Send(host).reply.status == 421, kName, "another Host is refused");
  RigRequest oversized = RigPost(kDrivePath, R"({"slot":0,"device":"none","path":""})", rig.session);
  oversized.declared_length = std::to_string(prvsly::admin::kBodyBytesMax + 1);
  Check(rig.Send(oversized).reply.status == 413, kName, "an oversized body is refused");
  Check(rig.Get(kStartPath).reply.status == 404, kName, "a state-changing route does not accept GET");
  Check(s_Requests.start_from.empty() && s_Requests.drives.empty() && s_Requests.restarts == 0 && s_Requests.switch_offs == 0, kName,
        "no transport refusal causes an action");
}

/** @brief The dimension action uses the same settings path as F12, including for recovery without a ROM. */
void TestDimension() {
  SystemRig rig;
  const RigSent enabled = rig.Post(kDimensionPath, R"({"enabled":true,"memory_mb":64,"rom":"/roms/ND_step1_v43.BIN"})");
  Check(enabled.reply.status == 200 && s_Requests.dimension && s_Requests.dimension->dimension && s_Requests.dimension->dimension_memory == 3 &&
            s_Requests.dimension->dimension_rom.View() == "/roms/ND_step1_v43.BIN" && s_Requests.after == prvsly::machine::AfterSettings::RestartNext,
        kName, "enabling a NeXTdimension passes its memory and ROM through the F12 settings path");
  s_Requests = {};
  rig.emulator.SetReady(false);
  rig.emulator.SetRunning(false);
  const RigSent disabled = rig.Post(kDimensionPath, R"({"enabled":false})");
  Check(disabled.reply.status == 200 && s_Requests.dimension && !s_Requests.dimension->dimension &&
            s_Requests.dimension->dimension_rom.View().empty() && s_Requests.after == prvsly::machine::AfterSettings::RestartPi,
        kName, "disabling it for recovery needs neither a ROM nor a screenshot and restarts a stopped Pi");
  Check(rig.Post(kDimensionPath, R"({"enabled":true,"memory_mb":8})").reply.status == 400, kName, "an invalid memory size is refused");
  Check(rig.Post(kDimensionPath, R"({"memory_mb":32})").reply.status == 400, kName, "the enabled flag is required");
  s_Requests.pending = true;
  const RigSent busy = rig.Post(kDimensionPath, R"({"enabled":false})");
  Check(busy.reply.body.find("previous_busy") != std::string::npos, kName, "a pending Previous request alone blocks a dimension change");
}

/**
 * @brief Only the F12 setting closes native operations; a release keeps them.
 */
void TestAvailability() {
  SystemRig rig;
  s_UtcpEnabled = false;
  Check(rig.Get(kStatePath).reply.status == 403, kName, "utcp=0 closes the state route");
  Check(rig.Post(kStartPath).reply.status == 403, kName, "utcp=0 closes actions before they run");
  Check(rig.Post(kConnectionPath, R"({"slot":7,"connected":false})").reply.status == 403, kName, "utcp=0 closes the connection action");
  Check(rig.Post(kEjectPath, R"({"slot":7})").reply.status == 403, kName, "utcp=0 closes the eject action");
  Check(rig.Post(kBlankFloppyPath, R"({"bytes":"1474560"})").reply.status == 403, kName, "utcp=0 closes blank floppy creation");
  Check(s_Requests.start_from.empty() && s_Requests.connections.empty() && s_Requests.ejects.empty() && s_Requests.blank_floppies.empty(), kName,
        "no action runs while UTCP is disabled");
  s_UtcpEnabled = true;
  rig.platform.SetTestBuild(false);
  Check(rig.Get(kStatePath).reply.status == 200 && rig.Post(kRestartPath).reply.status == 200 && s_Requests.restarts == 1, kName,
        "a release keeps native state and restart available");
  s_Requests = {};
  Check(rig.Post(kConnectionPath, R"({"slot":7,"connected":false})").reply.status == 200 && s_Requests.connections.size() == 1, kName,
        "a release keeps the connection action");
  s_Requests = {};
  Check(rig.Post(kEjectPath, R"({"slot":7})").reply.status == 200 && s_Requests.ejects.size() == 1, kName, "a release keeps the eject action");
  s_Requests = {};
  Check(rig.Post(kBlankFloppyPath, R"({"bytes":"1474560"})").reply.status == 200 && s_Requests.blank_floppies.size() == 1, kName,
        "a release keeps blank floppy creation");
}

}  // namespace

CNF_PARAMS ConfigureParams;

extern "C" std::uint32_t *nd_vram_for_slot(int slot) {
  return slot > 0 && s_DimensionPresent ? &s_DimensionVram : nullptr;
}

extern "C" bool nd_video_enabled(int slot) {
  static_cast<void>(slot);
  return s_DimensionVideoEnabled;
}

/**
 * @brief Reads the UTCP switch and leaves every other setting at its fallback.
 *
 * @param name The setting key.
 *
 * @param fallback The fallback.
 * @return The mock value.
 */
extern "C" const char *prvsly_setting_text(const char *name, const char *fallback) {
  return std::string_view{name} == "utcp" ? (s_UtcpEnabled ? PRVSLY_SWITCH_ON : PRVSLY_SWITCH_OFF) : fallback;
}

namespace prvsly::machine {

/**
 * @brief Returns the test settings.
 * @return The settings.
 */
NextSettings ReadNextSettings() { return {.dimension = s_DimensionConfigured, .start_from = 1, .drives = DrivesWithDisk()}; }

void CloseWithSettings(const NextSettings &chosen, const NextSettings &shown, AfterSettings after) {
  static_cast<void>(shown);
  s_Requests.dimension = chosen;
  s_Requests.after = after;
}

}  // namespace prvsly::machine

/**
 * @brief Records a start-from request.
 *
 * @param path The requested path.
 */
extern "C" void prvsly_next_request_start_from(const char *path) {
  s_Requests.start_from.emplace_back(path);
  s_Requests.pending = true;
}

/**
 * @brief Records a drive request.
 *
 * @param slot The target.
 *
 * @param device The kind.
 *
 * @param path The image.
 *
 * @param write_protected The protection.
 * @return Whether it was accepted.
 */
extern "C" int prvsly_next_request_drive(unsigned slot, int device, const char *path, int write_protected) {
  if (!s_Requests.accept_drive) {
    return 0;
  }
  s_Requests.drives.push_back({.slot = slot, .device = device, .path = path, .write_protected = write_protected});
  s_Requests.pending = true;
  return 1;
}

/**
 * @brief Records a NeXT restart.
 */
extern "C" void prvsly_next_request_restart() {
  ++s_Requests.restarts;
  s_Requests.pending = true;
}

/**
 * @brief Records an immediate NeXT switch-off.
 */
extern "C" void prvsly_next_request_switch_off() {
  ++s_Requests.switch_offs;
  s_Requests.pending = true;
}

/**
 * @brief Records an optical or floppy connection change.
 *
 * @param slot The drive's place in the drive list.
 *
 * @param connected Whether the drive is connected.
 *
 * @return `1` for the test double.
 */
extern "C" int prvsly_next_request_drive_connection(unsigned slot, int connected) {
  s_Requests.connections.push_back({.slot = slot, .connected = connected});
  s_Requests.pending = true;
  return 1;
}

/**
 * @brief Records a drive eject.
 *
 * @param slot The drive's place in the drive list.
 *
 * @return `1` for the test double.
 */
extern "C" int prvsly_next_request_eject(unsigned slot) {
  s_Requests.ejects.push_back({.slot = slot});
  s_Requests.pending = true;
  return 1;
}

/**
 * @brief Records a blank floppy creation.
 *
 * @param bytes The requested image size.
 *
 * @param write_protected Whether the inserted image is protected.
 *
 * @return `1` for the test double.
 */
extern "C" int prvsly_next_request_blank_floppy(unsigned bytes, int write_protected) {
  s_Requests.blank_floppies.push_back({.bytes = bytes, .write_protected = write_protected});
  s_Requests.pending = true;
  return 1;
}

/**
 * @brief Reports the test's pending state.
 * @return `1` while a request is pending, otherwise `0`.
 */
extern "C" int prvsly_next_pending_requests() { return s_Requests.pending ? 1 : 0; }

/**
 * @brief Runs every native system-route test.
 * @return The check framework's result.
 */
int main() {
  TestASessionIsRequired();
  TestSystemState();
  TestDisplayState();
  TestSpeedAndMenu();
  TestStartFromDisk();
  TestSetDrive();
  TestSetDriveRefusals();
  TestDriveConnectionAndEject();
  TestBlankFloppy();
  TestPreviousControls();
  TestTransportRefusals();
  TestDimension();
  TestAvailability();
  TestJsonResponse();
  return prvsly::test::Finish();
}
