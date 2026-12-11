/**
 * @file system_routes_test.cpp
 * @brief Tests the authenticated native system and Previous routes through the frame, and the stream of the NeXT's run state (`state_stream.hpp`).
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "core/next/next_dialog.hpp"
#include "core/next/next_images.hpp"
#include "core/next/next_screen.hpp"
#include "core/settings/settings.h"
#include "core/settings/utcp_open.hpp"
#include "emulator/dimension/i860_faults.hpp"

#include "host/settings.h"
#include "emulator/previous/machine/next_machine.h"
#include "emulator/previous/machine/next_settings.hpp"
#include "emulator/previous/machine/state.hpp"
#include "interface/admin-emulator/fixed_emulator.hpp"
#include "interface/admin-frame/fixed_platform.hpp"
#include "interface/admin-frame/frame_rig.hpp"
#include "interface/admin-http/server_events.hpp"
#include "interface/admin-utcp/json_response.hpp"
#include "interface/admin-utcp/state_stream.hpp"
#include "interface/admin-utcp/system_routes.hpp"
#include "interface/admin-utcp/system_state.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::admin::CookieOf;
using prvsly::admin::DimensionRun;
using prvsly::admin::FixedEmulator;
using prvsly::admin::FixedPlatform;
using prvsly::admin::kEventBytesMax;
using prvsly::admin::kRigNow;
using prvsly::admin::kStateCheckEverySeconds;
using prvsly::admin::kStreamsPerSource;
using prvsly::admin::Rig;
using prvsly::admin::RigGet;
using prvsly::admin::RigPost;
using prvsly::admin::RigRequest;
using prvsly::admin::RigSent;
using prvsly::admin::RunState;
using prvsly::admin::SendThrough;
using prvsly::admin::SourceAddress;
using prvsly::admin::StateStream;
using prvsly::admin::StreamCount;
using prvsly::admin::SystemRoutes;
using prvsly::dimension::FaultIndex;
using prvsly::dimension::I860Fault;
using prvsly::dimension::I860Faults;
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
/// The frames from the NeXT in the network the tests publish: `7`.
constexpr std::uint32_t kFramesFromNext = 7;
/// The frames to it: `5`.
constexpr std::uint32_t kFramesToNext = 5;
/// The frames waiting for it: `1`.
constexpr std::uint32_t kQueuedFrames = 1;
/// The frames for it dropped for want of room: `2`.
constexpr std::uint32_t kDroppedFrames = 2;
/// A Turbo's transmitter that sends: `0x80`.
constexpr std::uint8_t kSendingMode = 0x80;
/// A Turbo's receiver that takes broadcasts and frames for its own address: `0xA2`.
constexpr std::uint8_t kTurboReceiverMode = 0xA2;
/// The chip's connection in thin wire: `2`.
constexpr std::uint8_t kThinWire = 2;
/// A number past the chip's connections: `4`.
constexpr std::uint8_t kNoConnection = 4;
/// The bytes of a BOOTP answer in the receive buffer: `342`.
constexpr std::uint32_t kAnswerBytes = 342;
/// The data access faults the i860 of `SomeFaults()` has taken: `2`.
constexpr std::uint64_t kDataAccessFaults = 2;
/// Where its last one happened: `0xf8001000`.
constexpr std::uint32_t kFaultAddress = 0xf8001000U;
/// The `dimension` member of a halted i860 with `SomeFaults()`, its address `kFaultAddress` in decimal.
constexpr std::string_view kHaltedWithFaults =
    R"("dimension":{"halted":true,"faults":{"unknown_instruction":0,"trap_instruction":0,"overflow":0,"instruction_access":0,"data_access":2,)"
    R"("floating_point":0},"last_fault":{"kind":"data_access","address":4160753664}})";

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
   * @brief Sets the yields, sleeps and waits for a set event the scheduler took from another core.
   *
   * @param calls The count `Facts()` gives from now on.
   */
  void SetSchedulerCalls(std::uint32_t calls) { m_SchedulerCalls = calls; }

  /**
   * @brief Delegates the hostname.
   * @return The fixed hostname.
   */
  [[nodiscard]] std::string_view Hostname() const override { return m_Base.Hostname(); }

  /**
   * @brief Delegates the product.
   * @return The fixed product.
   */
  [[nodiscard]] std::string_view Product() const override { return m_Base.Product(); }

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
   * @brief Returns the fixed facts with the test-build flag and the scheduler's calls from another core changed.
   * @return The facts.
   */
  [[nodiscard]] prvsly::admin::MachineFacts Facts() const override {
    prvsly::admin::MachineFacts facts = m_Base.Facts();
    facts.test_build = m_TestBuild;
    facts.secondary_core_scheduler_calls = m_SchedulerCalls;
    return facts;
  }

private:
  FixedPlatform m_Base;                 ///< The delegated implementation.
  bool m_TestBuild = true;              ///< Whether this is a test build; `true` by default.
  std::uint32_t m_SchedulerCalls = 0;   ///< The calls the scheduler took from another core; `0` by default.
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
  std::optional<prvsly::machine::DimensionChange> dimension;  ///< The NeXTdimension change last asked for; none at the start.
};

/// The request log shared by the C mocks.
RequestLog s_Requests;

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
 * @brief The settings most tests publish: the start from a SCSI disk, the
 *        test disk in the first drive, no NeXTdimension, and the CPU board's
 *        monitor.
 * @return Them.
 */
prvsly::machine::SettingsReading TestSettings() { return {.next = {.start_from = 1, .drives = DrivesWithDisk()}}; }

/**
 * @brief Clears the request log and publishes the settings used by most
 *        tests; the dialog is the rig's `FixedEmulator`'s, none at its start.
 */
void ResetRequests() {
  s_Requests = {};
  prvsly::SetUtcpOpen(true);
  prvsly::machine::PublishSettings(TestSettings());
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
  rig.emulator.SetDialog(prvsly::next::Dialog::NoStartDiskScsi);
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

/** @brief The state names which of the pictures a test waits for NeXTSTEP shows, after the dialog, last in what Previous is doing. */
void TestScreenState() {
  SystemRig rig;
  Check(rig.Get(kStatePath).reply.body.find(R"("dialog":"none","screen":"other"})") != std::string::npos, kName,
        "a NeXT that shows neither its Workspace nor its Power panel says other, after its dialog");
  rig.emulator.SetShown(prvsly::next::Screen::Workspace);
  Check(rig.Get(kStatePath).reply.body.find(R"("screen":"workspace"})") != std::string::npos, kName, "the Workspace is structured, without a screenshot");
  rig.emulator.SetShown(prvsly::next::Screen::PowerPanel);
  Check(rig.Get(kStatePath).reply.body.find(R"("screen":"power_panel"})") != std::string::npos, kName, "and so is the Power panel");
}

/**
 * @brief The display state names both slot decisions and the board's actual presence and video state.
 */
void TestDisplayState() {
  SystemRig rig;
  prvsly::machine::SettingsReading shown = TestSettings();
  shown.next.dimension = true;
  shown.single_mode_slot = 2;
  shown.console_slot = 2;
  shown.dimension_present = true;
  shown.dimension_video_enabled = true;
  prvsly::machine::PublishSettings(shown);
  RigSent state = rig.Get(kStatePath);
  Check(state.reply.body.find(R"("mode":0)") != std::string::npos && state.reply.body.find(R"("single_mode_slot":2)") != std::string::npos &&
            state.reply.body.find(R"("console_slot":2)") != std::string::npos,
        kName, "single and console slots are reported independently");
  Check(state.reply.body.find(R"("dimension_configured":true)") != std::string::npos && state.reply.body.find(R"("dimension_present":true)") != std::string::npos &&
            state.reply.body.find(R"("dimension_video_enabled":true)") != std::string::npos,
        kName, "a configured board with VRAM and enabled video is structured");
  shown.dimension_video_enabled = false;
  prvsly::machine::PublishSettings(shown);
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
 * @brief The faults the tests give an i860.
 * @return `kDataAccessFaults` data access faults, the last at `kFaultAddress`, and no other.
 */
I860Faults SomeFaults() {
  I860Faults faults;
  faults.counts.at(FaultIndex(I860Fault::kDataAccess)) = kDataAccessFaults;
  faults.last = I860Fault::kDataAccess;
  faults.last_address = kFaultAddress;
  return faults;
}

/**
 * @brief Publishes a speed reading with a NeXTdimension's i860 in a given state, or without a board.
 * @param board The i860's halt and faults; none for no board.
 * @param i860_cycles The i860's counter where a board is active.
 */
void PublishDimension(const std::optional<DimensionRun> &board, std::uint64_t i860_cycles = kI860Cycles) {
  prvsly::machine::PublishSpeed({.uptime_microseconds = kReadingMicroseconds,
                                 .m68k_cycles = kM68kCycles,
                                 .m68k_megahertz = kMegahertz,
                                 .i860_cycles = board ? std::optional(i860_cycles) : std::nullopt,
                                 .i860_megahertz = kMegahertz,
                                 .i860_halted = board && board->halted,
                                 .i860_faults = board ? board->faults : I860Faults{}});
}

/** @brief The state names the i860's halt and faults after what Previous is doing, and `null` there without a board. */
void TestDimensionState() {
  SystemRig rig;
  PublishDimension(std::nullopt);
  Check(rig.Get(kStatePath).reply.body.find(R"("dialog":"none","screen":"other"},"dimension":null,"display":)") != std::string::npos, kName,
        "without a NeXTdimension the state's dimension is null");
  PublishDimension(DimensionRun{.halted = true, .faults = SomeFaults()});
  Check(rig.Get(kStatePath).reply.body.find(std::string(kHaltedWithFaults) + R"(,"display":)") != std::string::npos, kName,
        "with one it names whether its i860 is halted, every kind's count, and the last fault's kind and address");
  PublishDimension(DimensionRun{});
  Check(rig.Get(kStatePath).reply.body.find(R"("dimension":{"halted":false,)") != std::string::npos &&
            rig.Get(kStatePath).reply.body.find(R"("last_fault":null)") != std::string::npos,
        kName, "an i860 that runs and has taken no fault has no last fault");
}

/**
 * @brief The state gives the latest speed reading, `null` for the i860 without a board, and whether the Control Board shows.
 */
void TestSpeedAndMenu() {
  SystemRig rig;
  Check(rig.Get(kStatePath).reply.body.find(R"("speed":null,"network":null,"menu":false)") != std::string::npos, kName,
        "before the emulator's first tick the state has no speed reading and no network, and no menu shows");
  const std::string time = R"("speed":{"uptime_microseconds":)" + std::to_string(kReadingMicroseconds);
  prvsly::machine::PublishSpeed({.uptime_microseconds = kReadingMicroseconds,
                                 .m68k_cycles = kM68kCycles,
                                 .m68k_megahertz = kMegahertz,
                                 .i860_cycles = std::nullopt,
                                 .i860_megahertz = kMegahertz});
  Check(rig.Get(kStatePath).reply.body.find(time + R"(,"m68k":)" + ClockText(kM68kCycles) + R"(,"i860":null,"disk":)") != std::string::npos, kName,
        "a reading without a NeXTdimension gives the m68k's counter and null for the i860");
  prvsly::machine::PublishSpeed({.uptime_microseconds = kReadingMicroseconds,
                                 .m68k_cycles = kM68kCycles,
                                 .m68k_megahertz = kMegahertz,
                                 .i860_cycles = kI860Cycles,
                                 .i860_megahertz = kMegahertz});
  Check(rig.Get(kStatePath).reply.body.find(time + R"(,"m68k":)" + ClockText(kM68kCycles) + R"(,"i860":)" + ClockText(kI860Cycles) + R"(,"disk":)") !=
            std::string::npos,
        kName, "a reading with one gives the i860's counter and clock as well");
  prvsly::machine::SetMenuShown(true);
  Check(rig.Get(kStatePath).reply.body.find(R"("menu":true)") != std::string::npos, kName, "the Control Board that shows is structured");
  prvsly::machine::SetMenuShown(false);
  Check(rig.Get(kStatePath).reply.body.find(R"("menu":false)") != std::string::npos, kName, "and so is the menu once it closed");
}

/**
 * @brief The state gives the disk work and the speed report's time per kind
 *        since the machine started, each total under its own key, after the
 *        i860 and in microseconds.
 */
void TestDiskAndProfileTotals() {
  SystemRig rig;
  /// Distinct totals, so a key written with another's value fails.
  constexpr prvsly::machine::DiskTotals kDisk{.file_reads = 11,
                                              .file_read_bytes = 12,
                                              .file_read_microseconds = 13,
                                              .file_writes = 14,
                                              .file_write_bytes = 15,
                                              .file_write_microseconds = 16,
                                              .scsi_transfers = 17,
                                              .scsi_modeled_microseconds = 18};
  prvsly::machine::SpeedReading reading{.uptime_microseconds = kReadingMicroseconds,
                                        .m68k_cycles = kM68kCycles,
                                        .m68k_megahertz = kMegahertz,
                                        .i860_megahertz = kMegahertz,
                                        .disk = kDisk};
  /// The first kind's total; each kind after it one more.
  constexpr std::uint64_t kFirstKindMicroseconds = 21;
  for (std::size_t kind = 0; kind < reading.profile_microseconds.size(); ++kind) {
    reading.profile_microseconds.at(kind) = kFirstKindMicroseconds + kind;
  }
  prvsly::machine::PublishSpeed(reading);
  Check(rig.Get(kStatePath).reply.body.find(
            R"("i860":null,"disk":{"file_reads":11,"file_read_bytes":12,"file_read_microseconds":13,"file_writes":14,)"
            R"("file_write_bytes":15,"file_write_microseconds":16,"scsi_transfers":17,"scsi_modeled_microseconds":18},)"
            R"("profile_microseconds":{"frames":21,"network":22,"sound":23,"files":24,"disk":25,"sleeping":26}},"network":)") !=
            std::string::npos,
        kName, "every disk total and every kind's time is written under its own key, the kinds by the log's words");
}

/**
 * @brief The text the state writes the notifications posted as.
 * @param counts The counts.
 * @return `"notifications":{"admin":A,"missing_disk":M,"previous":P}`, after the menu and before the start device.
 */
std::string NotificationsText(const prvsly::machine::NotificationCounts &counts) {
  return R"("menu":false,"notifications":{"admin":)" + std::to_string(counts.admin) + R"(,"missing_disk":)" +
         std::to_string(counts.missing_disk) + R"(,"previous":)" + std::to_string(counts.previous) + R"(},"start_from":)";
}

/** @brief The state counts the notifications posted of each kind, after the menu, so a test tells whether one came after its seconds are up. */
void TestNotificationsState() {
  SystemRig rig;
  const prvsly::machine::NotificationCounts before = prvsly::machine::NotificationsPosted();
  Check(rig.Get(kStatePath).reply.body.find(NotificationsText(before)) != std::string::npos, kName,
        "the state names the notifications posted of each kind after the menu");
  prvsly::machine::NoteNotificationPosted(PRVSLY_NOTICE_ADMIN);
  prvsly::machine::NoteNotificationPosted(PRVSLY_NOTICE_PREVIOUS);
  const prvsly::machine::NotificationCounts after{
      .admin = before.admin + 1, .missing_disk = before.missing_disk, .previous = before.previous + 1};
  Check(rig.Get(kStatePath).reply.body.find(NotificationsText(after)) != std::string::npos, kName,
        "and counts each one posted with its own kind");
}

/**
 * @brief The network the tests publish: SLiRP started with frames each way, and a Turbo's chip in thin wire that
 *        receives an answer.
 * @param connection The chip's connection; `kThinWire` by default.
 * @return It.
 */
prvsly::machine::NetworkReading TestNetwork(std::uint8_t connection = kThinWire) {
  return {.slirp = {.started = true,
                    .frames_from_next = kFramesFromNext,
                    .frames_to_next = kFramesToNext,
                    .queued = kQueuedFrames,
                    .dropped = kDroppedFrames},
          .chip = {.transmitter_mode = kSendingMode,
                   .receiver_mode = kTurboReceiverMode,
                   .connection = connection,
                   .receiving = true,
                   .receive_buffer_bytes = kAnswerBytes}};
}

/**
 * @brief Publishes a speed reading without a NeXTdimension that holds a network.
 * @param network The network.
 */
void PublishNetwork(const prvsly::machine::NetworkReading &network) {
  prvsly::machine::PublishSpeed({.uptime_microseconds = kReadingMicroseconds,
                                 .m68k_cycles = kM68kCycles,
                                 .m68k_megahertz = kMegahertz,
                                 .i860_megahertz = kMegahertz,
                                 .network = network});
}

/**
 * @brief The state gives the NeXT's network after the speed, from the same reading: SLiRP's frames, and the Ethernet
 *        chip with its connection by name and its registers as numbers.
 */
void TestNetworkState() {
  SystemRig rig;
  PublishNetwork(TestNetwork());
  const std::string slirp = R"("network":{"slirp":{"started":true,"frames_from_next":)" + std::to_string(kFramesFromNext) +
                            R"(,"frames_to_next":)" + std::to_string(kFramesToNext) + R"(,"queued":)" + std::to_string(kQueuedFrames) +
                            R"(,"dropped":)" + std::to_string(kDroppedFrames) + "}";
  const std::string chip = R"(,"ethernet":{"connection":"thin_wire","receiving":true,"transmitter_status":0,"transmitter_mask":0,)"
                           R"("transmitter_mode":)" + std::to_string(kSendingMode) + R"(,"receiver_status":0,"receiver_mask":0,)"
                           R"("receiver_mode":)" + std::to_string(kTurboReceiverMode) + R"(,"reset":0,"receive_buffer_bytes":)" +
                           std::to_string(kAnswerBytes) + R"(,"transmit_buffer_bytes":0}},"menu":)";
  const std::string body = rig.Get(kStatePath).reply.body;
  Check(body.find(R"("sleeping":0}},)" + slirp + chip) != std::string::npos, kName,
        "the network follows the speed: SLiRP's frames each way, the queue and the drops, and the chip's connection by name, "
        "whether it receives, its registers and its buffers' bytes");
  PublishNetwork(TestNetwork(kNoConnection));
  Check(rig.Get(kStatePath).reply.body.find(R"("ethernet":{"connection":"unknown",)") != std::string::npos, kName,
        "a connection past the chip's four is unknown");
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
  std::array<prvsly::admin::JsonBodies::Lease *, prvsly::admin::kJsonBodiesMax> held{};
  for (prvsly::admin::JsonBodies::Lease *&lease : held) {
    lease = bodies.Take();
    Check(lease != nullptr, kName, "a response body can be held");
  }
  prvsly::admin::Answer busy{buffer};
  prvsly::admin::SendJson(busy, bodies, write);
  Check(busy.Status() == 503 && busy.Reason() == prvsly::admin::kReasonBodiesBusy, kName, "no free response body reports busy");
  for (const prvsly::admin::JsonBodies::Lease *lease : held) {
    lease->Release();
  }
  text.assign(prvsly::admin::kJsonBodyRoomStart, 'x');
  prvsly::admin::Answer large{buffer};
  prvsly::admin::SendJson(large, bodies, write);
  const prvsly::admin::BodySource *large_source = large.Source();
  Check(large.Status() == 200 && large_source != nullptr && large_source->Size() > prvsly::admin::kJsonBodyRoomStart, kName,
        "a response larger than the room it starts with goes out whole");
  if (large_source != nullptr) {
    large_source->Release();
  }
  constexpr prvsly::json::TextRoom kSmallRoom{.start = 16, .most = 64};  // smaller than the text, so no room fits it
  prvsly::admin::Answer failed{buffer};
  prvsly::admin::SendJson(failed, bodies, write, kSmallRoom);
  Check(failed.Status() == 500 && failed.Reason() == prvsly::admin::kReasonServerError, kName, "a response that fits no room reports a server error");
  Check(bodies.LentCount() == 0, kName, "the failed response releases its body");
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

/** @brief The dimension action is a request the emulator carries out, also for recovery without a ROM or a running Previous. */
void TestDimension() {
  SystemRig rig;
  const RigSent enabled = rig.Post(kDimensionPath, R"({"enabled":true,"memory_mb":64,"rom":"/roms/ND_step1_v43.BIN"})");
  Check(prvsly::admin::TrueIn(enabled.reply.body, "accepted") && s_Requests.dimension && s_Requests.dimension->enabled &&
            s_Requests.dimension->memory == 3 && s_Requests.dimension->rom.View() == "/roms/ND_step1_v43.BIN",
        kName, "enabling a NeXTdimension asks the emulator for it with its memory and ROM");
  s_Requests = {};
  rig.emulator.SetReady(false);
  rig.emulator.SetRunning(false);
  const RigSent disabled = rig.Post(kDimensionPath, R"({"enabled":false})");
  Check(prvsly::admin::TrueIn(disabled.reply.body, "accepted") && s_Requests.dimension && !s_Requests.dimension->enabled &&
            !s_Requests.dimension->memory && s_Requests.dimension->rom.View().empty(),
        kName, "disabling it for recovery needs neither a ROM nor a screenshot nor a running Previous");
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
  // The setting itself stays on (`prvsly_setting_text()` below), so only the switch closes the routes.
  prvsly::SetUtcpOpen(false);
  Check(rig.Get(kStatePath).reply.status == 403, kName, "utcp=0 closes the state route");
  Check(rig.Post(kStartPath).reply.status == 403, kName, "utcp=0 closes actions before they run");
  Check(rig.Post(kConnectionPath, R"({"slot":7,"connected":false})").reply.status == 403, kName, "utcp=0 closes the connection action");
  Check(rig.Post(kEjectPath, R"({"slot":7})").reply.status == 403, kName, "utcp=0 closes the eject action");
  Check(rig.Post(kBlankFloppyPath, R"({"bytes":"1474560"})").reply.status == 403, kName, "utcp=0 closes blank floppy creation");
  Check(s_Requests.start_from.empty() && s_Requests.connections.empty() && s_Requests.ejects.empty() && s_Requests.blank_floppies.empty(), kName,
        "no action runs while UTCP is disabled");
  prvsly::SetUtcpOpen(true);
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

/// The suite's name in every check of the state stream.
constexpr const char *kStreamName = "state stream";
/// Where the browser of a test stream comes from: `0x0a000009`.
constexpr SourceAddress kStreamSource = 0x0a000009;
/// What every state event starts with: its kind, and the data's object up to the kernel's commit.
constexpr std::string_view kStateEventStart = "event: state\ndata: {\"kernel\":{\"commit\":\"abc1234\"";
/// The member both clocks are written as, which no event carries.
constexpr std::string_view kClockMember = "\"uptime_seconds\"";
/// How long before a look is due a test asks, in seconds: `0.05`, half the interval between two looks.
constexpr double kBeforeTheLook = kStateCheckEverySeconds / 2;
/// The longest commit a build reports: a whole hash of 40 digits and `-dirty` (`scripts/build/version.py`).
constexpr std::string_view kLongestCommit = "0123456789abcdef0123456789abcdef01234567-dirty";
/// A start's name other than `FixedPlatform::kBoot`, as a restart of the Pi makes one.
constexpr std::string_view kNextBoot = "ffeeddccbbaa99887766554433221100";
/// The NeXT's running seconds a test sets, so a clock moves between two looks: `7200`.
constexpr std::uint32_t kLaterUptime = 7200;

/** @brief A state stream over a test kernel and NeXT, its place counted as a route counts it. */
struct StreamRig {
  FixedPlatform platform;   ///< The kernel.
  FixedEmulator emulator;   ///< The NeXT.
  StreamCount count;        ///< The places of the streams; Activity Monitor's limits, as `StreamCount` has them by default.
  StateStream stream;       ///< The stream under test.
  double now = kRigNow;     ///< The server's clock, in seconds; `kRigNow` at the start.

  /** @brief Puts the requests and the dialog as most tests have them. */
  StreamRig() { ResetRequests(); }

  /** @brief Opens the stream the way the route does, its place counted first, at `now`. */
  void Open() {
    static_cast<void>(count.Take(kStreamSource));
    stream.Open({.platform = &platform, .emulator = &emulator, .count = &count, .source = kStreamSource}, now);
  }

  /** @brief Asks the stream for an event at `now`. @return The event's bytes; empty if none came. */
  std::string Next() {
    std::array<char, kEventBytesMax> out{};
    const std::size_t size = stream.Next(now, out);
    return {out.data(), size};
  }

  /** @brief Moves the clock on to the next look and asks the stream for an event. @return The event's bytes; empty if none came. */
  std::string NextLook() {
    now += kStateCheckEverySeconds;
    return Next();
  }
};

/**
 * @brief Writes the run state as an event carries it.
 * @param run The run state.
 * @return The JSON object; empty if it did not fit one event's room.
 */
std::string RunStateText(const RunState &run) {
  std::array<char, kEventBytesMax> room{};
  prvsly::json::Writer body(room);
  prvsly::admin::WriteRunStateWithoutClocks(body, run);
  return body.Failed() ? std::string{} : std::string(body.Written());
}

/** @brief A stream nobody opened sends nothing. */
void TestAStateStreamNotOpenSendsNothing() {
  StreamRig rig;
  Check(!rig.stream.InUse() && rig.Next().empty(), kStreamName, "a stream nobody watches has no event");
}

/** @brief The first look sends the state at once: the kernel's build and start and what Previous is doing, without the clocks. */
void TestTheFirstStateIsSentAtOnce() {
  StreamRig rig;
  rig.Open();
  const std::string first = rig.Next();
  Check(first.starts_with(kStateEventStart) && first.ends_with(R"(,"menu":false})" "\n\n"), kStreamName,
        "the first event is the state, sent at once, which ends with the Control Board that does not show");
  Check(first.find(R"("test_build":true,"boot":"00112233445566778899aabbccddeeff")") != std::string::npos, kStreamName, "it names the kernel's build and its start");
  Check(first.find(R"("previous":{"running":true,"ready":true,"starts":1,"pending_requests":false,"dialog":"none","screen":"other"})") != std::string::npos, kStreamName,
        "it says what Previous is doing");
  Check(first.find(kClockMember) == std::string::npos, kStreamName, "and it carries neither clock");
}

/** @brief A state that does not change sends nothing, look after look. */
void TestNothingIsSentWithoutAChange() {
  StreamRig rig;
  rig.Open();
  static_cast<void>(rig.Next());
  Check(rig.NextLook().empty() && rig.NextLook().empty(), kStreamName, "while nothing changes, no look sends an event");
}

/** @brief Each change sends one event at the next look, and only one. */
void TestEachChangeSendsOneEvent() {
  StreamRig rig;
  rig.Open();
  static_cast<void>(rig.Next());
  rig.emulator.SetRunning(false);
  rig.now = kRigNow + kBeforeTheLook;
  Check(rig.Next().empty(), kStreamName, "a change before the next look waits for it");
  rig.now = kRigNow + kStateCheckEverySeconds;
  const std::string stopped = rig.Next();
  Check(stopped.starts_with(kStateEventStart) && stopped.find(R"("running":false)") != std::string::npos, kStreamName, "the look sends the change");
  Check(rig.NextLook().empty(), kStreamName, "and the look after it sends nothing more");
  rig.emulator.SetDialog(prvsly::next::Dialog::SwitchedOff);
  Check(rig.NextLook().find(R"("dialog":"switched_off")") != std::string::npos && rig.NextLook().empty(), kStreamName, "a new dialog is one event");
  rig.emulator.SetShown(prvsly::next::Screen::PowerPanel);
  Check(rig.NextLook().find(R"("screen":"power_panel")") != std::string::npos && rig.NextLook().empty(), kStreamName,
        "the Power panel NeXTSTEP shows is one event");
  rig.emulator.SetShown(prvsly::next::Screen::Workspace);
  Check(rig.NextLook().find(R"("screen":"workspace")") != std::string::npos && rig.NextLook().empty(), kStreamName, "and so is its Workspace");
  s_Requests.pending = true;
  Check(rig.NextLook().find(R"("pending_requests":true)") != std::string::npos && rig.NextLook().empty(), kStreamName, "a pending request is one event");
  rig.platform.SetBoot(kNextBoot);
  Check(rig.NextLook().find(kNextBoot) != std::string::npos && rig.NextLook().empty(), kStreamName, "a new start of the kernel is one event");
}

/** @brief A board coming, the i860 taking a fault and the i860 halting are one event each, and its counter moving on is none. */
void TestTheI860SendsAnEventOnEachChange() {
  PublishDimension(std::nullopt);
  StreamRig rig;
  rig.Open();
  Check(rig.Next().ends_with(R"("dimension":null,"menu":false})" "\n\n"), kStreamName, "without a NeXTdimension the event's dimension is null");
  PublishDimension(DimensionRun{});
  Check(rig.NextLook().find(R"("dimension":{"halted":false,)") != std::string::npos && rig.NextLook().empty(), kStreamName,
        "a board that becomes active is one event");
  PublishDimension(DimensionRun{}, kI860Cycles + kI860Cycles);
  Check(rig.NextLook().empty(), kStreamName, "the i860's counter moving on sends no event");
  PublishDimension(DimensionRun{.faults = SomeFaults()});
  Check(rig.NextLook().find(R"("data_access":2,)") != std::string::npos && rig.NextLook().empty(), kStreamName, "a fault the i860 takes is one event");
  PublishDimension(DimensionRun{.halted = true, .faults = SomeFaults()});
  Check(rig.NextLook().find(kHaltedWithFaults) != std::string::npos && rig.NextLook().empty(), kStreamName,
        "the i860 halting is one event, which names its faults as the state does");
}

/** @brief The Control Board opening and closing are one event each, which says so in the same words as the state. */
void TestTheMenuSendsAnEventOnEachChange() {
  StreamRig rig;
  rig.Open();
  static_cast<void>(rig.Next());
  prvsly::machine::SetMenuShown(true);
  Check(rig.NextLook().ends_with(R"("menu":true})" "\n\n") && rig.NextLook().empty(), kStreamName, "the Control Board that opens is one event");
  prvsly::machine::SetMenuShown(false);
  Check(rig.NextLook().ends_with(R"("menu":false})" "\n\n") && rig.NextLook().empty(), kStreamName, "and the menu that closes is one event again");
}

/** @brief The network's frames moving on send no event, and no event carries the network. */
void TestTheNetworkSendsNoEvent() {
  PublishNetwork({});
  StreamRig rig;
  rig.Open();
  Check(rig.Next().find(R"("network")") == std::string::npos, kStreamName, "an event carries no network");
  PublishNetwork(TestNetwork());
  Check(rig.NextLook().empty(), kStreamName, "SLiRP's frames and the chip changing send no event, as they do with every frame");
}

/** @brief The clocks change every second and send nothing. */
void TestTheClocksAreLeftOut() {
  StreamRig rig;
  rig.Open();
  static_cast<void>(rig.Next());
  rig.emulator.SetUptime(kLaterUptime);
  Check(rig.NextLook().empty(), kStreamName, "the NeXT's running seconds moving on send no event");
  const RunState earlier = prvsly::admin::ReadRunState(rig.platform, rig.emulator);
  RunState later = earlier;
  later.facts.uptime_seconds += kLaterUptime;
  later.previous.uptime = kLaterUptime + kLaterUptime;
  Check(RunStateText(earlier) == RunStateText(later) && RunStateText(later).find(kClockMember) == std::string::npos, kStreamName,
        "two states that differ in the clocks alone are written alike, the kernel's clock as well");
}

/** @brief The state's kernel object ends with the calls the scheduler took from another core, and no event carries them. */
void TestSchedulerCallsFromAnotherCore() {
  /// The calls from another core the test gives the scheduler: `3`.
  constexpr std::uint32_t kSchedulerCalls = 3;
  /// The member's name with the colon after it, as the state writes it before the count.
  const std::string member = R"("secondary_core_scheduler_calls":)";
  SystemRig rig;
  Check(rig.Get(kStatePath).reply.body.find(member + R"(0},"previous":)") != std::string::npos, kName,
        "a kernel whose scheduler took no call from another core says 0, at the end of its kernel object");
  rig.platform.SetSchedulerCalls(kSchedulerCalls);
  Check(rig.Get(kStatePath).reply.body.find(member + std::to_string(kSchedulerCalls) + R"(},"previous":)") != std::string::npos, kName,
        "and the calls it took are counted there");
  const std::string event = RunStateText(prvsly::admin::ReadRunState(rig.platform, rig.emulator));
  Check(!event.empty() && event.find(member) == std::string::npos, kStreamName,
        "an event leaves the count out, so a loop that yields on another core sends none");
}

/** @brief The state and its events name the HDMI ports a display is plugged into, and each change is one event. */
void TestHdmiDisplays() {
  /// HDMI1 alone, as `MachineFacts::hdmi_displays` has it: bit `1`.
  constexpr std::uint8_t kHdmi1 = 0b10;
  /// Both ports: bits `0` and `1`.
  constexpr std::uint8_t kBoth = 0b11;
  StreamRig rig;
  Check(prvsly::admin::ReadSystemState(rig.platform, rig.emulator).run.facts.hdmi_displays == 0, kName, "a machine without a display has none");
  rig.Open();
  const std::string first = rig.Next();
  Check(first.find(R"("boot":"00112233445566778899aabbccddeeff","hdmi_displays":[],"picture":null})") != std::string::npos, kStreamName,
        "without a display the kernel's ports are an empty list, after its start");
  rig.platform.SetHdmiDisplays(kHdmi1);
  Check(rig.NextLook().find(R"("hdmi_displays":[1],"picture":null})") != std::string::npos && rig.NextLook().empty(), kStreamName,
        "a display plugged into HDMI1 is one event that names the port");
  rig.platform.SetHdmiDisplays(kBoth);
  Check(rig.NextLook().find(R"("hdmi_displays":[0,1],"picture":null})") != std::string::npos, kStreamName, "two displays name both ports, in order");
  rig.platform.SetHdmiDisplays(0);
  Check(rig.NextLook().find(R"("hdmi_displays":[],"picture":null})") != std::string::npos && rig.NextLook().empty(), kStreamName,
        "and both unplugged are one event again");
  std::array<char, prvsly::admin::kJsonBodyRoomStart> room{};
  prvsly::json::Writer body(room);
  rig.platform.SetHdmiDisplays(kHdmi1);
  prvsly::admin::WriteSystemState(body, prvsly::admin::ReadSystemState(rig.platform, rig.emulator));
  Check(std::string_view(body.Written()).find(R"("hdmi_displays":[1],"picture":null,"secondary_core_scheduler_calls":)") != std::string::npos, kName,
        "the system state names them in its kernel object");
}

/** @brief The state and its events name the port and mode the picture goes to, and each change is one event. */
void TestPicture() {
  /// The picture on HDMI0 at 2048x1536, as next5's panel shows it.
  constexpr prvsly::ShownPicture kLargeOnHdmi0{.width = 2048, .height = 1536, .port = 0, .sent = true};
  /// The picture on HDMI1 at 1024x600, after it moved there with another display's mode.
  constexpr prvsly::ShownPicture kSmallOnHdmi1{.width = 1024, .height = 600, .port = 1, .sent = true};
  /// The picture in the firmware's framebuffer at 1920x1080.
  constexpr prvsly::ShownPicture kFirmware{.width = 1920, .height = 1080, .port = prvsly::kFirmwarePort, .sent = true};
  /// The picture on HDMI1 at 1024x768 and the cube's second display on HDMI0, as next5 shows them once HDMI0 came back.
  constexpr prvsly::ShownPicture kSecondOnHdmi0{
      .width = 1024, .height = 768, .port = 1, .sent = true, .second_port = 0, .second_open = true};
  /// The same picture with the cube's second display open and shown on no port.
  constexpr prvsly::ShownPicture kSecondNowhere{
      .width = 1024, .height = 768, .port = 1, .sent = true, .second_port = prvsly::kFirmwarePort, .second_open = true};
  StreamRig rig;
  rig.Open();
  Check(rig.Next().find(R"("hdmi_displays":[],"picture":null})") != std::string::npos, kStreamName,
        "a picture sent nowhere is null, after the ports");
  rig.platform.SetPicture(kLargeOnHdmi0);
  Check(rig.NextLook().find(R"("picture":{"port":0,"width":2048,"height":1536}})") != std::string::npos && rig.NextLook().empty(),
        kStreamName, "a picture the kernel sends to HDMI0 is one event that names the port and the mode's size");
  rig.platform.SetPicture(kSmallOnHdmi1);
  Check(rig.NextLook().find(R"("picture":{"port":1,"width":1024,"height":600}})") != std::string::npos && rig.NextLook().empty(),
        kStreamName, "a picture that moves to another port in another mode is one event");
  rig.platform.SetPicture(kFirmware);
  Check(rig.NextLook().find(R"("picture":{"port":null,"width":1920,"height":1080}})") != std::string::npos, kStreamName,
        "the firmware's framebuffer names no port, since the firmware chooses it");
  rig.platform.SetPicture(kSecondOnHdmi0);
  Check(rig.NextLook().find(R"("picture":{"port":1,"width":1024,"height":768,"second":0}})") != std::string::npos &&
            rig.NextLook().empty(),
        kStreamName, "the cube's second display names its port after the picture's mode");
  rig.platform.SetPicture(kSecondNowhere);
  Check(rig.NextLook().find(R"("picture":{"port":1,"width":1024,"height":768,"second":null}})") != std::string::npos &&
            rig.NextLook().empty(),
        kStreamName, "a second display open but shown on no port is null, one event");
  rig.platform.SetPicture({});
  Check(rig.NextLook().find(R"("picture":null})") != std::string::npos && rig.NextLook().empty(), kStreamName,
        "a picture that goes nowhere again is one event");
  std::array<char, prvsly::admin::kJsonBodyRoomStart> room{};
  prvsly::json::Writer body(room);
  rig.platform.SetPicture(kLargeOnHdmi0);
  prvsly::admin::WriteSystemState(body, prvsly::admin::ReadSystemState(rig.platform, rig.emulator));
  Check(std::string_view(body.Written()).find(R"("picture":{"port":0,"width":2048,"height":1536},"secondary_core_scheduler_calls":)") !=
            std::string::npos,
        kName, "the system state names it in its kernel object");
}

/** @brief The state with the longest values there are fits one event. */
void TestTheLongestStateFitsOneEvent() {
  RunState longest;
  longest.facts.commit = kLongestCommit;
  longest.facts.boot = FixedPlatform::kBoot;
  longest.facts.hdmi_displays = std::numeric_limits<std::uint8_t>::max();
  longest.facts.picture = {.width = std::numeric_limits<std::uint16_t>::max(),
                           .height = std::numeric_limits<std::uint16_t>::max(),
                           .port = 1,
                           .sent = true,
                           .second_port = 0,
                           .second_open = true};
  longest.previous.starts = std::numeric_limits<std::uint32_t>::max();
  longest.previous.dialog = prvsly::next::Dialog::NoStartDiskOptical;
  longest.previous.screen = prvsly::next::Screen::PowerPanel;
  I860Faults most;
  most.counts.fill(std::numeric_limits<std::int64_t>::max());
  most.last = I860Fault::kUnknownInstruction;
  most.last_address = std::numeric_limits<std::uint32_t>::max();
  longest.dimension = DimensionRun{.faults = most};
  const std::string text = RunStateText(longest);
  std::array<char, kEventBytesMax> out{};
  Check(!text.empty() && prvsly::http::WriteEvent(prvsly::admin::kEventState, text, out) != 0, kStreamName,
        "the longest commit, a start's name, every HDMI port a byte can name, the largest picture, the most starts, the longest dialog and screen and an i860 whose every count is the largest the writer's integers hold, "
        "its last fault the longest kind at the highest address, fit one event, every flag written as `false`, the Control Board's as well");
}

/** @brief A stream that ended is free, sends nothing and gave its place back once. */
void TestEndingGivesThePlaceBack() {
  StreamRig rig;
  rig.Open();
  rig.stream.Ended();
  Check(!rig.stream.InUse() && rig.NextLook().empty(), kStreamName, "a stream that ended is free and sends nothing");
  rig.stream.Ended();
  std::size_t taken = 0;
  while (rig.count.Take(kStreamSource)) {
    ++taken;
  }
  Check(taken == kStreamsPerSource, kStreamName, "its place went back, once, so the source may open all it is allowed to");
}

/** @brief The next browser is sent the state at once, though it did not change since the one before saw it. */
void TestAReopenedStreamSendsTheStateAgain() {
  StreamRig rig;
  rig.Open();
  static_cast<void>(rig.Next());
  rig.stream.Ended();
  rig.Open();
  Check(rig.Next().starts_with(kStateEventStart), kStreamName, "a stream opened again sends the state at once");
}

/// The route that streams the run state.
constexpr std::string_view kEventsPath = "/api/test/events";
/// A page of another origin than the machine's own.
constexpr std::string_view kForeignPage = "http://attacker.example";
/// A source other than the rig's, for a stream asked for from another machine: `0x0a000002`.
constexpr SourceAddress kOtherSource = 0x0a000002;

/**
 * @brief Asks for the event stream with the rig's session.
 * @param rig The rig.
 * @param origin The `Origin` header; none if empty, which is the default.
 * @param source Where the request comes from; `prvsly::admin::kRigSource` by default.
 * @return What came back, with the stream it opened.
 */
RigSent OpenEvents(SystemRig &rig, std::string_view origin = {}, SourceAddress source = prvsly::admin::kRigSource) {
  RigRequest request = RigGet(kEventsPath, prvsly::admin::kRigHost, origin);
  request.cookie = rig.session;
  request.source = source;
  return rig.Send(request);
}

/** @brief The stream needs a session, as every route of the test API does, and opens for one. */
void TestTheEventStreamNeedsASession() {
  SystemRig rig;
  const RigSent refused = rig.Send(RigGet(kEventsPath));
  Check(refused.stream == nullptr && refused.reply.status == 403, kStreamName, "a browser without a session is refused before a stream opens");
  const RigSent opened = OpenEvents(rig);
  Check(opened.stream != nullptr && opened.reply.status == 200 && opened.reply.HeadHas("Content-Type: text/event-stream") && opened.reply.closing, kStreamName,
        "with a session the stream opens as event-stream, ending with the connection");
  std::array<char, kEventBytesMax> out{};
  const std::size_t size = opened.stream != nullptr ? opened.stream->Next(kRigNow, out) : 0;
  Check(std::string_view(out.data(), size).starts_with(kStateEventStart), kStreamName, "and its first event is the run state, at once");
}

/** @brief The `utcp` setting switched off closes the stream with the other native routes. */
void TestUtcpOffClosesTheEventStream() {
  SystemRig rig;
  prvsly::SetUtcpOpen(false);
  const RigSent refused = OpenEvents(rig);
  Check(refused.stream == nullptr && refused.reply.status == 403 && prvsly::admin::TextOf(refused.reply.body, "reason") == "utcp.unavailable", kStreamName,
        "utcp=0 refuses the stream");
}

/** @brief A stream asked for by a page of another origin is refused; one from the machine's own page, or naming none, opens. */
void TestAnotherOriginIsRefusedTheEventStream() {
  SystemRig rig;
  const RigSent foreign = OpenEvents(rig, kForeignPage);
  Check(foreign.stream == nullptr && foreign.reply.status == 403 && prvsly::admin::TextOf(foreign.reply.body, "reason") == prvsly::admin::kReasonAnotherOrigin, kStreamName,
        "a page of another origin is refused the stream");
  const RigSent own = OpenEvents(rig, prvsly::admin::kRigOwnPage);
  Check(own.stream != nullptr, kStreamName, "the machine's own page is given it");
  Check(OpenEvents(rig).stream != nullptr, kStreamName, "and so is a request that names no page, as a client outside a browser sends it");
}

/** @brief The stream takes no query and no body. */
void TestTheEventStreamTakesNoInput() {
  SystemRig rig;
  RigRequest query = RigGet(std::string(kEventsPath) + "?since=1");
  query.cookie = rig.session;
  const RigSent with_query = rig.Send(query);
  Check(with_query.stream == nullptr && with_query.reply.status == 400, kStreamName, "a query is refused");
  RigRequest body = RigGet(kEventsPath);
  body.cookie = rig.session;
  body.body = "{}";
  body.declared_length = std::to_string(body.body.size());
  const RigSent with_body = rig.Send(body);
  Check(with_body.stream == nullptr && with_body.reply.status == 400, kStreamName, "and so is a body");
}

/** @brief Two streams are open at most, from one source or two, and a place given back is taken by the next. */
void TestAThirdEventStreamIsRefused() {
  SystemRig rig;
  const RigSent first = OpenEvents(rig);
  const RigSent second = OpenEvents(rig);
  Check(first.stream != nullptr && second.stream != nullptr && first.stream != second.stream, kStreamName, "one source opens two streams");
  const RigSent third = OpenEvents(rig);
  Check(third.stream == nullptr && third.reply.status == 503 && prvsly::admin::TextOf(third.reply.body, "reason") == prvsly::admin::kReasonTooManyStreams, kStreamName,
        "a third is refused with 503");
  Check(OpenEvents(rig, {}, kOtherSource).stream == nullptr, kStreamName, "from another source as well, since two are all the admin keeps");
  if (first.stream != nullptr) {
    first.stream->Ended();
  }
  Check(OpenEvents(rig, {}, kOtherSource).stream != nullptr, kStreamName, "a stream that ended gives its place to the next that asks");
}

}  // namespace

/**
 * @brief Stands in for the settings the Control Board rewrites on the emulator's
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
 * @brief Records a NeXTdimension change.
 * @param change The change asked for.
 * @return `true` for the test double.
 */
bool RequestDimension(const DimensionChange &change) {
  s_Requests.dimension = change;
  s_Requests.pending = true;
  return true;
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
  TestScreenState();
  TestDisplayState();
  TestSpeedAndMenu();
  TestDiskAndProfileTotals();
  TestNotificationsState();
  TestNetworkState();
  TestDimensionState();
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
  TestAStateStreamNotOpenSendsNothing();
  TestTheFirstStateIsSentAtOnce();
  TestNothingIsSentWithoutAChange();
  TestEachChangeSendsOneEvent();
  TestTheI860SendsAnEventOnEachChange();
  TestTheMenuSendsAnEventOnEachChange();
  TestTheNetworkSendsNoEvent();
  TestTheClocksAreLeftOut();
  TestSchedulerCallsFromAnotherCore();
  TestHdmiDisplays();
  TestPicture();
  TestTheLongestStateFitsOneEvent();
  TestEndingGivesThePlaceBack();
  TestAReopenedStreamSendsTheStateAgain();
  TestTheEventStreamNeedsASession();
  TestUtcpOffClosesTheEventStream();
  TestAnotherOriginIsRefusedTheEventStream();
  TestTheEventStreamTakesNoInput();
  TestAThirdEventStreamIsRefused();
  return prvsly::test::Finish();
}
