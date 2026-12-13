/**
 * @file test_routes_test.cpp
 * @brief Tests the routes only a test build has (`test_routes.hpp`): which routes exist, what each hands to the machine, and how a refusal of the machine is answered.
 *
 * Each test hands a request to the routes as the frame would and reads the
 * answer. The machine is a fake that records what it was asked and gives the
 * replies the test sets.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/profiler/recording.hpp"
#include "core/profiler/recording_bytes.hpp"
#include "core/settings/first_start_files.hpp"
#include "core/testing/allocation_failure.hpp"
#include "core/testing/check.hpp"
#include "interface/admin-frame/body_source.hpp"
#include "interface/admin-frame/frame_rig.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-http/request_head.hpp"
#include "interface/admin-kernel/prefix_switch.hpp"
#include "interface/admin-test/test_machine.hpp"
#include "interface/admin-test/test_routes.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using prvsly::TestApiReply;
using prvsly::TestApiScreenshot;
using prvsly::admin::Answer;
using prvsly::admin::DigestOutcome;
using prvsly::admin::DiscRemoval;
using prvsly::admin::SystemDigest;
using prvsly::admin::ProfileOpen;
using prvsly::admin::ProfileStart;
using prvsly::admin::ProfileStop;
using prvsly::admin::ProfileStopped;
using prvsly::admin::Request;
using prvsly::admin::RouteAccess;
using prvsly::admin::DiskFileRemoval;
using prvsly::FirstStartFile;
using prvsly::admin::TestDiskMaking;
using prvsly::admin::TestMachine;
using prvsly::admin::TestRoutes;
using prvsly::http::Method;
using prvsly::test::Check;

constexpr const char *kName = "test routes";
constexpr std::size_t kBodyBytes = 256;
constexpr std::size_t kHeadBytes = 2048;
constexpr std::array<std::uint8_t, 5> kLogBytes{'l', 'o', 'g', '\n', '!'};
constexpr std::array<unsigned char, 4> kPpmBytes{'P', '6', 0x00, 0xFF};
/// What the fake machine's picture of the cube's display holds, other bytes than `kPpmBytes`, so an answer shows which of the two it sent.
constexpr std::array<unsigned char, 4> kCubePpmBytes{'P', '6', 0x11, 0x22};
/// What the fake machine's firmware settings hold.
constexpr std::string_view kConfigBytes = "[all]\n#os_prefix=kernel\n";
/// A new `config.txt` with the layout a kernel install needs: one prefix line, turned off as `card/config.txt` ships it.
constexpr std::string_view kReadyConfig = "[pi4]\narm_boost=1\n[all]\n#os_prefix=kernel\ncmdline=/cmdline.txt\n";
/// What the fake machine's files of a card's first start hold.
constexpr std::string_view kFirstStartBytes = "#cloud-config\nhostname: \"next5\"\n";

/// The digest the fake machine's disks hash to: bytes `0x00` to `0x13`, whose hexadecimal digits are `kDigestDigits`.
constexpr prvsly::crypto::Sha1Digest kDigest{0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x10, 0x11, 0x12, 0x13};
/// The size of the fake machine's disk that `kDigest` is the SHA-1 of: `2012774400` bytes, as an unpacked system's.
constexpr std::uint64_t kDigestDiskBytes = 2012774400;
/// How the answer of a digest that read the whole disk writes it.
constexpr std::string_view kDigestRead = "{\"read\":2012774400,\"of\":2012774400,\"sha1\":\"000102030405060708090a0b0c0d0e0f10111213\"}";
/// How the answer of a digest that read part of the disk writes it.
constexpr std::string_view kDigestReading = "{\"read\":16777216,\"of\":2012774400}";

/** @brief A machine that records what it was asked and gives the replies a test sets. */
class FakeMachine final : public TestMachine {
public:
  TestApiScreenshot screenshot{.reply = {}, .ppm = kPpmBytes};  ///< What `Screen()` gives; a PPM of `kPpmBytes` by default.
  TestApiScreenshot cube_screenshot{.reply = {}, .ppm = kCubePpmBytes};  ///< What `CubeScreen()` gives; a PPM of `kCubePpmBytes` by default.
  TestApiReply key_reply{};                                     ///< What `Key()` gives; `200` by default.
  TestApiReply mouse_reply{};                                   ///< What `Mouse()` gives; `200` by default.
  TestApiReply card_reply{};                                    ///< What `Card()` gives; `200` by default.
  TestApiReply wifi_reply{};                                    ///< What `RemoveWifi()` gives; `200` by default.
  TestApiReply password_reply{};                                ///< What `RemovePassword()` gives; `200` by default.
  DiscRemoval disc_outcome = DiscRemoval::kRemoved;             ///< What `RemoveDisc()` gives; `kRemoved` by default.
  DiskFileRemoval system_outcome = DiskFileRemoval::kRemoved;       ///< What `RemoveSystem()` gives; `kRemoved` by default.
  DiskFileRemoval backup_outcome = DiskFileRemoval::kRemoved;       ///< What `RemoveBackup()` gives; `kRemoved` by default.
  SystemDigest digest{.outcome = DigestOutcome::kRead, .digest = kDigest, .read = kDigestDiskBytes, .of = kDigestDiskBytes};  ///< What `DigestSystem()` gives; a disk of `kDigestDiskBytes` read whole to `kDigest` by default.
  TestDiskMaking disk_outcome = TestDiskMaking::kMade;              ///< What `MakeDisk()` gives; `kMade` by default.
  bool log_readable = true;                                     ///< Whether `OpenLog()` gives the log; `true` by default.
  bool config_readable = true;                                  ///< Whether `OpenFirmwareConfig()` gives the file; `true` by default.
  TestApiReply config_reply{};                                  ///< What `ReplaceFirmwareConfig()` gives; `200` by default.
  std::string config_written;                                   ///< The text the last `ReplaceFirmwareConfig()` was given; empty at the start.
  bool first_start_file_held = true;                            ///< Whether `OpenFirstStartFile()` gives the file; `true` by default, `false` as for a card that holds none.
  TestApiReply first_start_reply{};                             ///< What `ReplaceFirstStartFile()` and `RemoveFirstStartFile()` give; `200` by default.
  std::optional<std::string> first_start_written;               ///< The text the last `ReplaceFirstStartFile()` was given; none at the start.
  std::optional<std::string_view> claim_code{"12345678"};       ///< What `ClaimCode()` gives; a code by default.
  ProfileStart start_outcome = ProfileStart::kStarted;          ///< What `StartProfile()` gives; `kStarted` by default.
  /// What `StopProfile()` gives; by default a stopped recording of `kStoppedPeriodUs`, with two of the machine's cores.
  ProfileStopped stopped{.outcome = ProfileStop::kStopped,
                         .period_us = kStoppedPeriodUs,
                         .seconds_held = 12.3456,
                         .bytes = 4096,
                         .cores = {{{.bytes_written = 1024, .records_overwritten = 0}, {.bytes_written = 2048, .records_overwritten = 7}}},
                         .core_count = 2};
  ProfileOpen open_outcome = ProfileOpen::kOpened;              ///< What `OpenProfile()` gives; `kOpened` by default.
  unsigned starts = 1;                                          ///< What `KeepStartsAtNextRestart()` gives; `1` by default, a count a restart has raised once.
  std::uint32_t period_asked = 0;                               ///< The period of the last `StartProfile()`; `0` before the first.
  bool hold_taken = true;                                       ///< What `HoldCard()` gives; `true` by default, `false` as while an earlier hold is not taken yet.
  std::uint32_t hold_asked = 0;                                 ///< The milliseconds of the last `HoldCard()`; `0` before the first.
  bool log_hold_taken = true;                                   ///< What `HoldLog()` gives; `true` by default, `false` as while an earlier hold is not taken yet.
  std::uint32_t log_hold_asked = 0;                             ///< The milliseconds of the last `HoldLog()`; `0` before the first.
  std::uint32_t admin_hold_asked = 0;                           ///< The milliseconds of the last `HoldAdmin()`; `0` before the first.
  std::string asked;                                            ///< The last call as `name:query`; empty at the start.

  /**
   * @brief The screen.
   * @return `screenshot`; after `SetLarge()` a large PPM of the call's own byte, in the one buffer the next call writes over, as the capture's buffer on the Pi.
   */
  TestApiScreenshot Screen() override {
    asked = "screen";
    if (m_bLarge) {
      ++m_nCalls;
      std::ranges::fill(m_Capture, static_cast<unsigned char>(kFirstMark + m_nCalls));
      return {.reply = {}, .ppm = m_Capture};
    }
    return screenshot;
  }

  /**
   * @brief The cube's own display.
   * @return `cube_screenshot`.
   */
  TestApiScreenshot CubeScreen() override {
    asked = "cube-screen";
    return cube_screenshot;
  }

  /** @brief A key. @param query The query. @return `key_reply`. */
  TestApiReply Key(std::string_view query) override {
    asked = "key:" + std::string(query);
    return key_reply;
  }

  /** @brief The mouse. @param query The query. @return `mouse_reply`. */
  TestApiReply Mouse(std::string_view query) override {
    asked = "mouse:" + std::string(query);
    return mouse_reply;
  }

  /** @brief The test card. @param query The query. @return `card_reply`. */
  TestApiReply Card(std::string_view query) override {
    asked = "card:" + std::string(query);
    return card_reply;
  }

  /** @brief Removes the Wi-Fi file. @return `wifi_reply`. */
  TestApiReply RemoveWifi() override {
    asked = "remove-wifi";
    return wifi_reply;
  }

  /** @brief Removes the admin password. @return `password_reply`. */
  TestApiReply RemovePassword() override {
    asked = "remove-password";
    return password_reply;
  }

  /** @brief Removes a downloaded CD image. @param name Its file name. @return `disc_outcome`. */
  DiscRemoval RemoveDisc(std::string_view name) override {
    asked = "remove-disc:" + std::string(name);
    return disc_outcome;
  }

  /** @brief Removes a fetched system's disk. @param system The system. @return `system_outcome`. */
  DiskFileRemoval RemoveSystem(const prvsly::admin::KnownSystem &system) override {
    asked = "remove-system:" + std::string(system.identifier);
    return system_outcome;
  }

  /** @brief Hashes a fetched system's disk a part further. @param system The system. @param from Where it goes on from. @return `digest`. */
  SystemDigest DigestSystem(const prvsly::admin::KnownSystem &system, std::uint64_t from) override {
    asked = "system-digest:" + std::string(system.identifier) + ":" + std::to_string(from);
    return digest;
  }

  /** @brief Removes a copy of a disk. @param name Its file name. @return `backup_outcome`. */
  DiskFileRemoval RemoveBackup(std::string_view name) override {
    asked = "remove-backup:" + std::string(name);
    return backup_outcome;
  }

  /** @brief Writes a test disk. @param system The system. @return `disk_outcome`. */
  TestDiskMaking MakeDisk(const prvsly::admin::KnownSystem &system) override {
    asked = "make-disk:" + std::string(system.identifier);
    return disk_outcome;
  }

  /**
   * @brief The log, in a body of its own that holds a copy of it.
   * @return A body of `kLogBytes`, or after `SetLarge()` a large log of the call's own byte; `kAbsent` if `log_readable` is not set; `kBusy` if `kBodiesPerConnection` bodies are lent.
   */
  prvsly::admin::OpenedBody OpenLog() override {
    asked = "log";
    if (!log_readable) {
      return {.body = nullptr, .outcome = prvsly::admin::BodyOpen::kAbsent};
    }
    Bodies::Lease *lease = m_Bodies.Take();
    if (lease == nullptr) {
      return {.body = nullptr, .outcome = prvsly::admin::BodyOpen::kBusy};
    }
    bool assigned = false;
    if (m_bLarge) {
      ++m_nCalls;
      assigned = lease->Held().Assign(LargeOf(m_nCalls));
    } else {
      assigned = lease->Held().Assign(kLogBytes);
    }
    if (!assigned) {
      lease->Release();
      return {.body = nullptr, .outcome = prvsly::admin::BodyOpen::kBusy};
    }
    return {.body = lease, .outcome = prvsly::admin::BodyOpen::kOpened};
  }

  /**
   * @brief The firmware settings, in a body of its own that holds a copy of them.
   * @return A body of `kConfigBytes`; `kAbsent` if `config_readable` is not set; `kBusy` if `kBodiesPerConnection` bodies are lent, the log's included.
   */
  prvsly::admin::OpenedBody OpenFirmwareConfig() override {
    asked = "firmware-config";
    if (!config_readable) {
      return {.body = nullptr, .outcome = prvsly::admin::BodyOpen::kAbsent};
    }
    Bodies::Lease *lease = m_Bodies.Take();
    if (lease == nullptr) {
      return {.body = nullptr, .outcome = prvsly::admin::BodyOpen::kBusy};
    }
    if (!lease->Held().Assign(kConfigBytes)) {
      lease->Release();
      return {.body = nullptr, .outcome = prvsly::admin::BodyOpen::kBusy};
    }
    return {.body = lease, .outcome = prvsly::admin::BodyOpen::kOpened};
  }

  /** @brief Replaces the firmware settings. @param text The new file, kept in `config_written`. @return `config_reply`. */
  TestApiReply ReplaceFirmwareConfig(std::string_view text) override {
    asked = "replace-firmware-config";
    config_written = std::string(text);
    return config_reply;
  }

  /**
   * @brief A file of a card's first start, in a body of its own that holds a copy of it.
   * @param file The file, kept in `asked` by its name.
   * @return A body of `kFirstStartBytes`; `kAbsent` if `first_start_file_held` is not set; `kBusy` if `kBodiesPerConnection` bodies are lent, the log's included.
   */
  prvsly::admin::OpenedBody OpenFirstStartFile(FirstStartFile file) override {
    asked = "first-start-file:" + std::string(prvsly::FirstStartFileName(file));
    if (!first_start_file_held) {
      return {.body = nullptr, .outcome = prvsly::admin::BodyOpen::kAbsent};
    }
    Bodies::Lease *lease = m_Bodies.Take();
    if (lease == nullptr) {
      return {.body = nullptr, .outcome = prvsly::admin::BodyOpen::kBusy};
    }
    if (!lease->Held().Assign(kFirstStartBytes)) {
      lease->Release();
      return {.body = nullptr, .outcome = prvsly::admin::BodyOpen::kBusy};
    }
    return {.body = lease, .outcome = prvsly::admin::BodyOpen::kOpened};
  }

  /** @brief Replaces a file of a card's first start. @param file The file, kept in `asked` by its name. @param text The new file, kept in `first_start_written`. @return `first_start_reply`. */
  TestApiReply ReplaceFirstStartFile(FirstStartFile file, std::string_view text) override {
    asked = "replace-first-start-file:" + std::string(prvsly::FirstStartFileName(file));
    first_start_written = std::string(text);
    return first_start_reply;
  }

  /** @brief Removes a file of a card's first start. @param file The file, kept in `asked` by its name. @return `first_start_reply`. */
  TestApiReply RemoveFirstStartFile(FirstStartFile file) override {
    asked = "remove-first-start-file:" + std::string(prvsly::FirstStartFileName(file));
    return first_start_reply;
  }

  /** @brief The claim code the machine shows. @return `claim_code`. */
  std::optional<std::string_view> ClaimCode() override { return claim_code; }

  /** @brief Starts a profile. @param period_us The time between two samples. @return `start_outcome`. */
  ProfileStart StartProfile(std::uint32_t period_us) override {
    asked = "profile-start";
    period_asked = period_us;
    return start_outcome;
  }

  /** @brief Asks for a hold of the card. @param ms How long, kept in `hold_asked`. @return `hold_taken`. */
  bool HoldCard(std::uint32_t ms) override {
    asked = "card-hold";
    hold_asked = ms;
    return hold_taken;
  }

  /** @brief Asks for a hold of the log file's writer. @param ms How long, kept in `log_hold_asked`. @return `log_hold_taken`. */
  bool HoldLog(std::uint32_t ms) override {
    asked = "log-hold";
    log_hold_asked = ms;
    return log_hold_taken;
  }

  /** @brief Holds the admin, which the fake only records. @param ms How long, kept in `admin_hold_asked`. */
  void HoldAdmin(std::uint32_t ms) override {
    asked = "admin-hold";
    admin_hold_asked = ms;
  }

  /** @brief Stops the profile. @return `stopped`. */
  ProfileStopped StopProfile() override {
    asked = "profile-stop";
    return stopped;
  }

  /**
   * @brief The stopped recording.
   * @param recording Where it goes if `open_outcome` is `kOpened`: one core's records, read from the machine's own words as on the Pi.
   * @return `open_outcome`.
   */
  ProfileOpen OpenProfile(prvsly::profiler::RecordingBytes &recording) override {
    asked = "profile";
    if (open_outcome == ProfileOpen::kOpened) {
      const std::array<prvsly::profiler::CoreFigures, 1> figures{ProfileFigures()};
      const std::array<prvsly::profiler::HeldRuns, 1> runs{{{std::span<const std::uint32_t>(m_ProfileWords), std::span<const std::uint32_t>()}}};
      Check(recording.Assign(ProfileHeader(figures), runs), kName, "the test's own recording is one a header describes");
    }
    return open_outcome;
  }

  /** @brief Keeps the start counter through the next restart. @return `starts`. */
  unsigned KeepStartsAtNextRestart() override {
    asked = "keep-starts";
    return starts;
  }

  /**
   * @brief What the recording of `OpenProfile()` reads as.
   * @return Its header's bytes and then its words' bytes as they lie in memory.
   */
  [[nodiscard]] std::string ProfileBytes() const {
    const std::array<prvsly::profiler::CoreFigures, 1> figures{ProfileFigures()};
    std::array<std::byte, prvsly::profiler::kHeaderBytesMax> room{};
    const std::size_t header = prvsly::profiler::WriteHeader(ProfileHeader(figures), room);
    std::string bytes;
    for (const std::byte byte : std::span<const std::byte>(room).first(header)) {
      bytes.push_back(std::to_integer<char>(byte));
    }
    for (const std::byte byte : std::as_bytes(std::span(m_ProfileWords))) {
      bytes.push_back(std::to_integer<char>(byte));
    }
    return bytes;
  }

  /** @brief Makes every screen, log and recording large, and every screen and log unlike the one before, so each takes several pieces of a connection's wire. */
  void SetLarge() {
    m_bLarge = true;
    m_ProfileWords.resize(kLargeBytes / sizeof(std::uint32_t));
    std::iota(m_ProfileWords.begin(), m_ProfileWords.end(), kFirstLargeWord);
  }

  /**
   * @brief What the screen or the log of a call after `SetLarge()` holds.
   * @param call The call, from `1`.
   * @return Its bytes.
   */
  static std::string LargeOf(unsigned call) { return std::string(kLargeBytes, static_cast<char>(kFirstMark + call)); }

private:
  static constexpr std::size_t kLargeBytes = 4 * prvsly::admin::kWireBytesMax;  ///< The bytes of a large screen or log: more than the two pieces an answer has read when another request comes.
  static constexpr unsigned char kFirstMark = 'a';  ///< The byte a large screen or log of call `0` would be of; call `n` is of the `n`-th byte after it.
  static constexpr std::uint32_t kStoppedPeriodUs = 250;  ///< The period of the recording `stopped` and `OpenProfile()` give, in microseconds.
  static constexpr std::uint32_t kFirstLargeWord = 0x0102'0304;  ///< The first word of a large recording; each further one is the next number, so no two pieces of it are alike.
  static constexpr std::array<std::string_view, 1> kProfileMarks{"NeXT frame"};  ///< The marks the recording of `OpenProfile()` names.

  /**
   * @brief The figures of the one core of `OpenProfile()`'s recording.
   * @return A core that wrote the words it holds and gave none up.
   */
  [[nodiscard]] prvsly::profiler::CoreFigures ProfileFigures() const {
    return {.words_written = m_ProfileWords.size(), .records_overwritten = 0, .words_held = static_cast<std::uint32_t>(m_ProfileWords.size())};
  }

  /**
   * @brief The header of `OpenProfile()`'s recording.
   * @param figures Its one core's figures, which outlive the header.
   * @return A header over them and `kProfileMarks`.
   */
  [[nodiscard]] static prvsly::profiler::Header ProfileHeader(std::span<const prvsly::profiler::CoreFigures> figures) {
    return {.commit = "abc1234", .board = "Fake", .clock_hz = 54'000'000, .period_us = kStoppedPeriodUs, .cores = figures, .marks = kProfileMarks};
  }

  /// The bodies the machine lends, one per connection the admin keeps.
  using Bodies = prvsly::admin::BodyLeases<prvsly::admin::HeldBytesBody, prvsly::admin::kBodiesPerConnection>;

  Bodies m_Bodies;                                            ///< The bodies of the log, of the firmware settings and of the files of a card's first start lent to answers; none lent at the start.
  bool m_bLarge = false;                                      ///< Whether screens and logs are large; `false` by default.
  unsigned m_nCalls = 0;                                      ///< The calls of `Screen()` and `OpenLog()` since `SetLarge()`; `0` by default.
  std::array<unsigned char, kLargeBytes> m_Capture{};         ///< The one buffer of large screens; all `0` by default.
  std::vector<std::uint32_t> m_ProfileWords{0x0403'0201, 0x0807'0605, 0x0C0B'0A09};  ///< The records of the recording's one core; three words whose bytes all differ by default, `kLargeBytes` of them after `SetLarge()`.
};

/** @brief An answer to a request, and what it was written as. */
struct Served {
  std::array<char, kBodyBytes> body{};  ///< The answer's JSON buffer.
  std::array<char, kHeadBytes> out{};   ///< Where the answer went.
  std::string written;                  ///< The bytes written, the head and a JSON body.
  Answer answer{body};                  ///< The answer.

  /** @brief Whether what was written holds a text. @param text What to look for. @return `true` if it does. */
  [[nodiscard]] bool Has(std::string_view text) const { return written.find(text) != std::string::npos; }
};

/** @brief The routes and their machine. */
struct Rig {
  FakeMachine machine;           ///< The machine the routes drive.
  TestRoutes routes{machine};    ///< The routes.
};

/**
 * @brief Gives a request to the routes.
 * @param routes The routes.
 * @param method The method.
 * @param target The request target: the path and a query.
 * @param piece The body.
 * @param served What it was answered with.
 */
void Serve(TestRoutes &routes, Method method, std::string_view target, std::string_view piece, Served &served) {
  const std::string raw = std::string(prvsly::http::MethodName(method)) + " " + std::string(target) + " HTTP/1.1\r\nHost: localhost:8810\r\n\r\n";
  prvsly::http::RequestHead head;
  Check(prvsly::http::ParseRequestHead(raw, head).state == prvsly::http::HeadState::kComplete, kName, "the test's own request is a head the parser reads");
  routes.Handle(Request{.head = &head, .body = piece, .source = 0, .now = 0.0}, served.answer);
  const std::size_t size = served.answer.Write(served.out);
  served.written = std::string(served.out.data(), size);
}

void TestWhichRoutesExist() {
  Rig rig;
  const std::array<std::string_view, 3> reads{"/api/test/screen", "/api/test/log", "/api/test/profile"};
  const std::array<std::string_view, 8> writes{"/api/test/key",        "/api/test/mouse",     "/api/test/card",     "/api/test/profile-start",
                                               "/api/test/profile-stop", "/api/test/card-hold", "/api/test/log-hold", "/api/test/admin-hold"};
  for (const std::string_view path : reads) {
    Check(rig.routes.AccessOf(Method::kGet, path) == RouteAccess::kSession && rig.routes.AccessOf(Method::kPost, path) == RouteAccess::kNone, kName,
          "what is read is for a session, with GET only");
  }
  for (const std::string_view path : writes) {
    Check(rig.routes.AccessOf(Method::kPost, path) == RouteAccess::kSession && rig.routes.AccessOf(Method::kGet, path) == RouteAccess::kNone, kName,
          "what changes the machine is for a session, with POST only");
  }
  Check(rig.routes.AccessOf(Method::kGet, "/api/test") == RouteAccess::kNone && rig.routes.AccessOf(Method::kGet, "/api/test/screens") == RouteAccess::kNone &&
            rig.routes.AccessOf(Method::kPost, "/api/test/kernel") == RouteAccess::kNone,
        kName, "no other path is a route of the set, the kernel's neither, which every build has");
}

void TestTheScreen() {
  Rig rig;
  Served shown;
  Serve(rig.routes, Method::kGet, "/api/test/screen", {}, shown);
  std::array<char, 8> piece{};
  Check(shown.answer.Status() == 200 && shown.answer.Source() != nullptr && shown.answer.Source()->Size() == kPpmBytes.size(), kName, "the screen is answered with the PPM as its body");
  Check(shown.Has("Content-Type: image/x-portable-pixmap") && shown.Has("Content-Length: 4"), kName, "of the right type and length");
  Check(shown.answer.Source()->Read(0, piece) == kPpmBytes.size() && piece.at(0) == 'P' && static_cast<unsigned char>(piece.at(3)) == 0xFF, kName, "which reads the PPM's bytes");
  rig.machine.screenshot = {.reply = {.status = 503, .text = "no picture yet\n"}, .ppm = {}};
  Served refused;
  Serve(rig.routes, Method::kGet, "/api/test/screen", {}, refused);
  Check(refused.answer.Status() == 503 && refused.answer.Reason() == "no picture yet" && refused.answer.Source() == nullptr, kName,
        "a screen the machine cannot give is refused with its reason, without the line end");
}

void TestKeysTheMouseAndTheCard() {
  Rig rig;
  Served key;
  Serve(rig.routes, Method::kPost, "/api/test/key?usage=4&pressed=2&id=7", {}, key);
  Check(key.answer.Status() == 200 && key.Has("{\"ok\":true}") && rig.machine.asked == "key:usage=4&pressed=2&id=7", kName, "a key request goes to the machine with its query, and is answered ok");
  Served mouse;
  Serve(rig.routes, Method::kPost, "/api/test/mouse?dx=1&dy=-2&buttons=0", {}, mouse);
  Check(mouse.answer.Status() == 200 && rig.machine.asked == "mouse:dx=1&dy=-2&buttons=0", kName, "so does a mouse request");
  Served card;
  Serve(rig.routes, Method::kPost, "/api/test/card?show=1", {}, card);
  Check(card.answer.Status() == 200 && rig.machine.asked == "card:show=1", kName, "and a card request");
  Served bare;
  Serve(rig.routes, Method::kPost, "/api/test/key", {}, bare);
  Check(rig.machine.asked == "key:", kName, "a request with no query gives the machine an empty one");
  rig.machine.key_reply = {.status = 400, .text = "usage needed\n"};
  rig.machine.mouse_reply = {.status = 503, .text = "the emulator is not reading the mouse\n"};
  rig.machine.card_reply = {.status = 400, .text = "show=0|1 needed\n"};
  Served bad_key;
  Serve(rig.routes, Method::kPost, "/api/test/key?usage=1", {}, bad_key);
  Served bad_mouse;
  Serve(rig.routes, Method::kPost, "/api/test/mouse?dx=1", {}, bad_mouse);
  Served bad_card;
  Serve(rig.routes, Method::kPost, "/api/test/card", {}, bad_card);
  Check(bad_key.answer.Status() == 400 && bad_key.answer.Reason() == "usage needed", kName, "a key the machine refuses is refused with its reason");
  Check(bad_mouse.answer.Status() == 503 && bad_mouse.answer.Reason() == "the emulator is not reading the mouse", kName, "a mouse movement the machine does not take is refused so");
  Check(bad_card.answer.Status() == 400 && bad_card.answer.Reason() == "show=0|1 needed", kName, "a card request the machine refuses is refused with its reason");
}

void TestRemovingWifi() {
  Rig rig;
  Check(rig.routes.AccessOf(Method::kPost, "/api/test/remove-wifi") == RouteAccess::kSession &&
            rig.routes.AccessOf(Method::kGet, "/api/test/remove-wifi") == RouteAccess::kNone,
        kName, "removing the Wi-Fi file is for a session, with POST only");
  Served removed;
  Serve(rig.routes, Method::kPost, "/api/test/remove-wifi", {}, removed);
  Check(removed.answer.Status() == 200 && removed.Has("{\"ok\":true}") && rig.machine.asked == "remove-wifi", kName,
        "the route asks the machine to remove the Wi-Fi file and answers ok");
  rig.machine.wifi_reply = {.status = 503, .text = "test.wifi-not-removed\n"};
  Served refused;
  Serve(rig.routes, Method::kPost, "/api/test/remove-wifi", {}, refused);
  Check(refused.answer.Status() == 503 && refused.answer.Reason() == "test.wifi-not-removed" && refused.answer.Source() == nullptr, kName,
        "a Wi-Fi file the machine cannot remove is refused with its reason");
}

void TestTheLog() {
  Rig rig;
  Served shown;
  Serve(rig.routes, Method::kGet, "/api/test/log", {}, shown);
  std::array<char, 8> piece{};
  Check(shown.answer.Status() == 200 && shown.answer.Source() != nullptr && shown.Has("Content-Type: text/plain; charset=utf-8") && shown.Has("Content-Length: 5"), kName,
        "the log is answered as plain text of its size");
  Check(shown.answer.Source()->Read(0, piece) == kLogBytes.size() && std::string_view(piece.data(), kLogBytes.size()) == "log\n!", kName, "which reads the log's bytes");
  rig.machine.log_readable = false;
  Served unreadable;
  Serve(rig.routes, Method::kGet, "/api/test/log", {}, unreadable);
  Check(unreadable.answer.Status() == 503 && unreadable.answer.Reason() == "test.log-unreadable" && unreadable.answer.Source() == nullptr, kName, "a log that cannot be read is refused");
}

void TestTheClaimCodeOnTheScreen() {
  Rig rig;
  Check(rig.routes.AccessOf(Method::kGet, "/api/test/claim-code") == prvsly::admin::RouteAccess::kPublic && rig.routes.AccessOf(Method::kPost, "/api/test/claim-code") == RouteAccess::kNone, kName,
        "the claim code is read with GET, without a session, since a machine without a password has none to give");
  Served shown;
  Serve(rig.routes, Method::kGet, "/api/test/claim-code", {}, shown);
  Check(shown.answer.Status() == 200 && shown.Has(R"({"code":"12345678"})"), kName, "it is the code the machine shows");
  rig.machine.claim_code = std::nullopt;
  Served none;
  Serve(rig.routes, Method::kGet, "/api/test/claim-code", {}, none);
  Check(none.answer.Status() == 404 && none.answer.Reason() == "test.no-claim-code", kName, "a machine that shows none says so");
}

void TestEveryBodyLentIsBusy() {
  Rig rig;
  std::array<Served, prvsly::admin::kTestScreensLent> screens{};
  for (Served &screen : screens) {
    Serve(rig.routes, Method::kGet, "/api/test/screen", {}, screen);
  }
  Served third;
  Serve(rig.routes, Method::kGet, "/api/test/screen", {}, third);
  Check(screens.back().answer.Status() == 200 && third.answer.Status() == 503 && third.answer.Reason() == prvsly::admin::kReasonBodiesBusy, kName,
        "a screen asked for while every copy is still going out is busy");
  std::array<Served, prvsly::admin::kBodiesPerConnection> logs{};
  for (Served &log : logs) {
    Serve(rig.routes, Method::kGet, "/api/test/log", {}, log);
  }
  Served more;
  Serve(rig.routes, Method::kGet, "/api/test/log", {}, more);
  Check(logs.back().answer.Status() == 200 && more.answer.Status() == 503 && more.answer.Reason() == prvsly::admin::kReasonBodiesBusy, kName,
        "a log asked for while every body of the machine is lent is busy");
}

/**
 * @brief Whether a request is refused before the machine hears of it.
 * @param rig The routes and their machine.
 * @param method The method.
 * @param target The request target.
 * @param piece The body.
 * @param status The status it is to be refused with.
 * @param reason The reason it is to be refused with.
 * @return `true` if the answer has both, hands over no body, and the machine was not asked.
 */
bool RefusedUnasked(Rig &rig, Method method, std::string_view target, std::string_view piece, int status, std::string_view reason) {
  rig.machine.asked.clear();
  Served served;
  Serve(rig.routes, method, target, piece, served);
  return served.answer.Status() == status && served.answer.Reason() == reason && served.answer.Source() == nullptr && rig.machine.asked.empty();
}

void TestTheCubeScreen() {
  Rig rig;
  Served shown;
  Serve(rig.routes, Method::kGet, "/api/test/screen?slot=0", {}, shown);
  std::array<char, 8> piece{};
  Check(shown.answer.Status() == 200 && rig.machine.asked == "cube-screen" && shown.answer.Source() != nullptr &&
            shown.answer.Source()->Read(0, piece) == kCubePpmBytes.size() && static_cast<unsigned char>(piece.at(3)) == kCubePpmBytes.at(3),
        kName, "slot 0 is answered with the picture of the cube's own display");
  rig.machine.cube_screenshot = {.reply = {.status = 503, .text = "no picture yet\n"}, .ppm = {}};
  Served refused;
  Serve(rig.routes, Method::kGet, "/api/test/screen?slot=0", {}, refused);
  Check(refused.answer.Status() == 503 && refused.answer.Reason() == "no picture yet", kName, "a cube's display the machine has no picture of is refused with its reason");
  for (const std::string_view target : {"/api/test/screen?slot=1", "/api/test/screen?slot=", "/api/test/screen?slot=0&slot=0", "/api/test/screen?side=0"}) {
    Check(RefusedUnasked(rig, Method::kGet, target, {}, 400, "test.screen-query"), kName, "a query other than slot=0 is refused before the machine is asked");
  }
}

/**
 * @brief Whether a request is refused as the machine refused it.
 * @param rig The routes and their machine, set to refuse.
 * @param method The method.
 * @param target The request target.
 * @param status The status it is to be refused with.
 * @param reason The reason it is to be refused with.
 * @return `true` if the answer has both and hands over no body.
 */
bool RefusedByMachine(Rig &rig, Method method, std::string_view target, int status, std::string_view reason) {
  Served served;
  Serve(rig.routes, method, target, {}, served);
  return served.answer.Status() == status && served.answer.Reason() == reason && served.answer.Source() == nullptr;
}

void TestRemovingThePassword() {
  Rig rig;
  const std::string path = "/api/test/remove-password";
  Check(rig.routes.AccessOf(Method::kPost, path) == RouteAccess::kSession && rig.routes.AccessOf(Method::kGet, path) == RouteAccess::kNone, kName,
        "removing the admin password is for a session, with POST only");
  Served removed;
  Serve(rig.routes, Method::kPost, path, {}, removed);
  Check(removed.answer.Status() == 200 && removed.Has("{\"ok\":true}") && rig.machine.asked == "remove-password", kName,
        "the route asks the machine to remove the password file and answers ok");
  Check(RefusedUnasked(rig, Method::kPost, path + "?all=1", {}, 400, "test.remove-password-input"), kName, "a removal with a query is refused, and the machine never hears of it");
  Check(RefusedUnasked(rig, Method::kPost, path, "{}", 400, "test.remove-password-input"), kName, "a removal with a body is refused so");
  rig.machine.password_reply = {.status = 503, .text = "test.password-not-removed\n"};
  Check(RefusedByMachine(rig, Method::kPost, path, 503, "test.password-not-removed"), kName, "a file the machine cannot remove is refused with its reason");
}

void TestRemovingADisc() {
  Rig rig;
  const std::string path = "/api/test/remove-disc";
  Check(rig.routes.AccessOf(Method::kPost, path) == RouteAccess::kSession && rig.routes.AccessOf(Method::kGet, path) == RouteAccess::kNone, kName,
        "removing a disc is for a session, with POST only");
  Served removed;
  Serve(rig.routes, Method::kPost, path + "?name=nextstep-3.3-developer.iso", {}, removed);
  Check(removed.answer.Status() == 200 && removed.Has("{\"ok\":true}") && rig.machine.asked == "remove-disc:nextstep-3.3-developer.iso", kName,
        "a file name goes to the machine as it is, and its removal is answered ok");
  Served decoded;
  Serve(rig.routes, Method::kPost, path + "?name=my+disc%2B1.iso", {}, decoded);
  Check(decoded.answer.Status() == 200 && rig.machine.asked == "remove-disc:my disc+1.iso", kName, "the name is decoded as a form writes it");
  const std::array<std::string_view, 6> outside{"name=", "name=discs/a.iso", "name=..%2Fa.iso", "name=a%5Cb.iso", "name=..", "name=a..iso"};
  for (const std::string_view query : outside) {
    Check(RefusedUnasked(rig, Method::kPost, path + "?" + std::string(query), {}, 400, "test.remove-disc-name"), kName,
          "an empty name, one with a path separator, written plain or encoded, and one with .. are refused, and the machine never hears of them");
  }
  const std::array<std::string_view, 3> other_queries{"file=a.iso", "name=a.iso&name=b.iso", "id=1&name=a.iso"};
  for (const std::string_view query : other_queries) {
    Check(RefusedUnasked(rig, Method::kPost, path + "?" + std::string(query), {}, 400, "test.remove-disc-query"), kName, "another key and a second parameter are refused");
  }
  Check(RefusedUnasked(rig, Method::kPost, path, {}, 400, "test.remove-disc-query"), kName, "a removal without a name is refused");
  Check(RefusedUnasked(rig, Method::kPost, path + "?name=a.iso", "{}", 400, "test.remove-disc-query"), kName, "a removal with a body is refused");
  rig.machine.disc_outcome = DiscRemoval::kAbsent;
  Check(RefusedByMachine(rig, Method::kPost, path + "?name=missing.iso", 404, "test.no-disc"), kName, "a file the folder does not hold is not found");
  rig.machine.disc_outcome = DiscRemoval::kFailed;
  Check(RefusedByMachine(rig, Method::kPost, path + "?name=a.iso", 503, "test.disc-not-removed"), kName, "a file the card would not delete says so");
}

void TestRemovingASystem() {
  Rig rig;
  const std::string path = "/api/test/remove-system";
  Check(rig.routes.AccessOf(Method::kPost, path) == RouteAccess::kSession && rig.routes.AccessOf(Method::kGet, path) == RouteAccess::kNone, kName,
        "removing a system is for a session, with POST only");
  Served removed;
  Serve(rig.routes, Method::kPost, path + "?name=nextstep-2.2", {}, removed);
  Check(removed.answer.Status() == 200 && removed.Has("{\"ok\":true}") && rig.machine.asked == "remove-system:nextstep-2.2", kName,
        "a known system goes to the machine, and its removal is answered ok");
  const std::array<std::string_view, 4> unknown{"name=", "name=nextstep-9.9", "name=..%2Fnextstep-2.2", "name=nextstep-2.2.dd"};
  for (const std::string_view query : unknown) {
    Check(RefusedUnasked(rig, Method::kPost, path + "?" + std::string(query), {}, 400, "test.remove-system-name"), kName,
          "a name that is no known system's identifier is refused, and the machine never hears of it");
  }
  const std::array<std::string_view, 2> other_queries{"system=nextstep-2.2", "name=nextstep-2.2&name=nextstep-3.3"};
  for (const std::string_view query : other_queries) {
    Check(RefusedUnasked(rig, Method::kPost, path + "?" + std::string(query), {}, 400, "test.remove-system-query"), kName, "another key and a second parameter are refused");
  }
  Check(RefusedUnasked(rig, Method::kPost, path + "?name=nextstep-2.2", "{}", 400, "test.remove-system-query"), kName, "a removal with a body is refused");
  rig.machine.system_outcome = DiskFileRemoval::kAbsent;
  Check(RefusedByMachine(rig, Method::kPost, path + "?name=nextstep-2.2", 404, "test.no-system"), kName, "a system whose disk the card does not hold is not found");
  rig.machine.system_outcome = DiskFileRemoval::kInADrive;
  Check(RefusedByMachine(rig, Method::kPost, path + "?name=nextstep-2.2", 409, "test.system-in-a-drive"), kName, "a disk in a drive is a conflict");
  rig.machine.system_outcome = DiskFileRemoval::kFailed;
  Check(RefusedByMachine(rig, Method::kPost, path + "?name=nextstep-2.2", 503, "test.system-not-removed"), kName, "a disk the card would not delete says so");
}

void TestDigestingASystem() {
  Rig rig;
  const std::string path = "/api/test/system-digest";
  Check(rig.routes.AccessOf(Method::kGet, path) == RouteAccess::kSession && rig.routes.AccessOf(Method::kPost, path) == RouteAccess::kNone, kName,
        "a system's digest is for a session, with GET only");
  Served read;
  Serve(rig.routes, Method::kGet, path + "?name=openstep-4.2&from=0", {}, read);
  Check(read.answer.Status() == 200 && read.Has(kDigestRead) && rig.machine.asked == "system-digest:openstep-4.2:0", kName,
        "a known system goes to the machine, and the SHA-1 of the disk read whole is answered in lowercase hexadecimal digits");
  rig.machine.digest = {.outcome = DigestOutcome::kReading, .read = 16777216, .of = kDigestDiskBytes};
  Served reading;
  Serve(rig.routes, Method::kGet, path + "?from=8388608&name=openstep-4.2", {}, reading);
  Check(reading.answer.Status() == 200 && reading.Has(kDigestReading) && !reading.Has("sha1") && rig.machine.asked == "system-digest:openstep-4.2:8388608", kName,
        "a part read is answered with how far it got and no SHA-1, in either order of the parameters");
  const std::array<std::string_view, 3> unknown{"name=&from=0", "name=nextstep-9.9&from=0", "name=openstep-4.2.dd&from=0"};
  for (const std::string_view query : unknown) {
    Check(RefusedUnasked(rig, Method::kGet, path + "?" + std::string(query), {}, 400, "test.system-digest-name"), kName,
          "a name that is no known system's identifier is refused, and the machine never hears of it");
  }
  const std::array<std::string_view, 6> other_queries{"", "name=openstep-4.2", "from=0", "system=openstep-4.2&from=0", "name=openstep-4.2&from=-1", "name=openstep-4.2&from=0&from=1"};
  for (const std::string_view query : other_queries) {
    Check(RefusedUnasked(rig, Method::kGet, path + "?" + std::string(query), {}, 400, "test.system-digest-query"), kName,
          "a missing parameter, another key, a from that is no number and a third parameter are refused");
  }
  Check(RefusedUnasked(rig, Method::kGet, path + "?name=openstep-4.2&from=0", "{}", 400, "test.system-digest-query"), kName, "a digest with a body is refused");
  rig.machine.digest = {.outcome = DigestOutcome::kAbsent};
  Check(RefusedByMachine(rig, Method::kGet, path + "?name=openstep-4.2&from=0", 404, "test.no-system"), kName, "a system whose disk the card does not hold is not found");
  rig.machine.digest = {.outcome = DigestOutcome::kElsewhere};
  Check(RefusedByMachine(rig, Method::kGet, path + "?name=openstep-4.2&from=5", 409, "test.system-digest-from"), kName, "a from where the reading does not stand is a conflict");
  rig.machine.digest = {.outcome = DigestOutcome::kFailed};
  Check(RefusedByMachine(rig, Method::kGet, path + "?name=openstep-4.2&from=0", 503, "test.system-unreadable"), kName, "a disk the card failed to read says so");
}

void TestRemovingABackup() {
  Rig rig;
  const std::string path = "/api/test/remove-backup";
  Check(rig.routes.AccessOf(Method::kPost, path) == RouteAccess::kSession && rig.routes.AccessOf(Method::kGet, path) == RouteAccess::kNone, kName,
        "removing a copy of a disk is for a session, with POST only");
  Served removed;
  Serve(rig.routes, Method::kPost, path + "?name=nextstep-3.3-1.dd", {}, removed);
  Check(removed.answer.Status() == 200 && removed.Has("{\"ok\":true}") && rig.machine.asked == "remove-backup:nextstep-3.3-1.dd", kName,
        "a file name goes to the machine as it is, and its removal is answered ok");
  const std::array<std::string_view, 6> outside{"name=", "name=backups/a.dd", "name=..%2Fnextstep-3.3.dd", "name=a%5Cb.dd", "name=..", "name=a..dd"};
  for (const std::string_view query : outside) {
    Check(RefusedUnasked(rig, Method::kPost, path + "?" + std::string(query), {}, 400, "test.remove-backup-name"), kName,
          "an empty name, one with a path separator, written plain or encoded, and one with .. are refused, and the machine never hears of them");
  }
  const std::array<std::string_view, 2> other_queries{"file=a.dd", "name=a.dd&name=b.dd"};
  for (const std::string_view query : other_queries) {
    Check(RefusedUnasked(rig, Method::kPost, path + "?" + std::string(query), {}, 400, "test.remove-backup-query"), kName, "another key and a second parameter are refused");
  }
  Check(RefusedUnasked(rig, Method::kPost, path + "?name=a.dd", "{}", 400, "test.remove-backup-query"), kName, "a removal with a body is refused");
  rig.machine.backup_outcome = DiskFileRemoval::kAbsent;
  Check(RefusedByMachine(rig, Method::kPost, path + "?name=a.dd", 404, "test.no-backup"), kName, "a copy the folder does not hold is not found");
  rig.machine.backup_outcome = DiskFileRemoval::kInADrive;
  Check(RefusedByMachine(rig, Method::kPost, path + "?name=a.dd", 409, "test.backup-in-a-drive"), kName, "a copy in a drive is a conflict");
  rig.machine.backup_outcome = DiskFileRemoval::kFailed;
  Check(RefusedByMachine(rig, Method::kPost, path + "?name=a.dd", 503, "test.backup-not-removed"), kName, "a copy the card would not delete says so");
}

void TestMakingATestDisk() {
  Rig rig;
  const std::string path = "/api/test/make-disk";
  Check(rig.routes.AccessOf(Method::kPost, path) == RouteAccess::kSession && rig.routes.AccessOf(Method::kGet, path) == RouteAccess::kNone, kName,
        "making a test disk is for a session, with POST only");
  Served made;
  Serve(rig.routes, Method::kPost, path + "?name=nextstep-2.2", {}, made);
  Check(made.answer.Status() == 200 && made.Has("{\"ok\":true}") && rig.machine.asked == "make-disk:nextstep-2.2", kName,
        "a known system goes to the machine, and its disk is answered ok");
  const std::array<std::string_view, 4> unknown{"name=", "name=nextstep-9.9", "name=..%2Fnextstep-2.2", "name=nextstep-2.2.dd"};
  for (const std::string_view query : unknown) {
    Check(RefusedUnasked(rig, Method::kPost, path + "?" + std::string(query), {}, 400, "test.make-disk-name"), kName,
          "a name that is no known system's identifier is refused, and the machine never hears of it");
  }
  const std::array<std::string_view, 2> other_queries{"system=nextstep-2.2", "name=nextstep-2.2&name=nextstep-3.3"};
  for (const std::string_view query : other_queries) {
    Check(RefusedUnasked(rig, Method::kPost, path + "?" + std::string(query), {}, 400, "test.make-disk-query"), kName, "another key and a second parameter are refused");
  }
  Check(RefusedUnasked(rig, Method::kPost, path, {}, 400, "test.make-disk-query"), kName, "a test disk without a name is refused");
  Check(RefusedUnasked(rig, Method::kPost, path + "?name=nextstep-2.2", "{}", 400, "test.make-disk-query"), kName, "a test disk with a body is refused");
  rig.machine.disk_outcome = TestDiskMaking::kPresent;
  Check(RefusedByMachine(rig, Method::kPost, path + "?name=nextstep-2.2", 409, "test.disk-present"), kName, "a system the card has a disk of already is a conflict");
  rig.machine.disk_outcome = TestDiskMaking::kFailed;
  Check(RefusedByMachine(rig, Method::kPost, path + "?name=nextstep-2.2", 503, "test.disk-not-made"), kName, "a disk the card would not take says so");
}

void TestReadingTheFirmwareSettings() {
  Rig rig;
  const std::string path = "/api/test/firmware-config";
  Check(rig.routes.AccessOf(Method::kGet, path) == RouteAccess::kSession && rig.routes.AccessOf(Method::kPost, path) == RouteAccess::kSession, kName,
        "the firmware settings are read with GET and replaced with POST, both for a session");
  Served shown;
  Serve(rig.routes, Method::kGet, path, {}, shown);
  std::string read(kConfigBytes.size() + 1, '\0');
  Check(shown.answer.Status() == 200 && shown.answer.Source() != nullptr && rig.machine.asked == "firmware-config" && shown.Has("Content-Type: text/plain; charset=utf-8") &&
            shown.Has("Content-Length: " + std::to_string(kConfigBytes.size())),
        kName, "they are answered as plain text of their size");
  Check(shown.answer.Source()->Read(0, read) == kConfigBytes.size() && read.substr(0, kConfigBytes.size()) == kConfigBytes, kName, "which reads the file's bytes");
  Check(RefusedUnasked(rig, Method::kGet, path + "?board=pi4", {}, 400, "test.firmware-config-query"), kName, "a read with a query is refused");
  Check(RefusedUnasked(rig, Method::kGet, path, "x", 400, "test.firmware-config-body"), kName, "a read with a body is refused");
  rig.machine.config_readable = false;
  Check(RefusedByMachine(rig, Method::kGet, path, 503, "test.firmware-config-unreadable"), kName, "a file the card cannot open is refused");
  Rig busy;
  std::array<Served, prvsly::admin::kBodiesPerConnection> held{};
  for (Served &served : held) {
    Serve(busy.routes, Method::kGet, path, {}, served);
  }
  Check(held.back().answer.Status() == 200 && RefusedByMachine(busy, Method::kGet, path, 503, prvsly::admin::kReasonBodiesBusy), kName,
        "a read while every body of the machine is lent is busy");
}

void TestReplacingTheFirmwareSettings() {
  Rig rig;
  const std::string path = "/api/test/firmware-config";
  Served replaced;
  Serve(rig.routes, Method::kPost, path, kReadyConfig, replaced);
  Check(replaced.answer.Status() == 200 && replaced.Has("{\"ok\":true}") && rig.machine.asked == "replace-firmware-config" && rig.machine.config_written == kReadyConfig, kName,
        "a new file with the layout an install needs goes to the machine whole, and is answered ok");
  std::string largest(kReadyConfig);
  largest.append(prvsly::admin::kConfigBytesMax - largest.size(), '#');
  Served at_the_limit;
  Serve(rig.routes, Method::kPost, path, largest, at_the_limit);
  Check(at_the_limit.answer.Status() == 200 && rig.machine.config_written.size() == prvsly::admin::kConfigBytesMax, kName, "a file of the most bytes an install reads is taken");
  largest.push_back('#');
  Check(RefusedUnasked(rig, Method::kPost, path, largest, 413, prvsly::admin::kReasonTooLarge), kName, "a file of one byte more is too large, and the card never hears of it");
  const std::array<std::string_view, 4> not_ready{"", "[all]\ncmdline=/cmdline.txt\n", "[all]\nos_prefix=other/\n", "[all]\n#os_prefix=kernel\nos_prefix=kernel/\n"};
  for (const std::string_view config : not_ready) {
    Check(RefusedUnasked(rig, Method::kPost, path, config, 400, "test.firmware-config-not-ready"), kName,
          "an empty file, one without the prefix line, one with another prefix and one with two prefix lines are refused, and the card never hears of them");
  }
  Check(RefusedUnasked(rig, Method::kPost, path + "?board=pi4", kReadyConfig, 400, "test.firmware-config-query"), kName, "a replacement with a query is refused");
  rig.machine.config_reply = {.status = 503, .text = "test.firmware-config-not-written\n"};
  Served refused;
  Serve(rig.routes, Method::kPost, path, kReadyConfig, refused);
  Check(refused.answer.Status() == 503 && refused.answer.Reason() == "test.firmware-config-not-written", kName, "a file the card could not write is refused with the machine's reason");
}

void TestReadingAFirstStartFile() {
  Rig rig;
  const std::string path = "/api/test/first-start-file";
  Check(rig.routes.AccessOf(Method::kGet, path) == RouteAccess::kSession && rig.routes.AccessOf(Method::kPost, path) == RouteAccess::kSession, kName,
        "a file of a card's first start is read with GET and replaced with POST, both for a session");
  for (const prvsly::FirstStartFilePlace &place : prvsly::kFirstStartFiles) {
    const std::string name(prvsly::FirstStartFileName(place.file));
    Served shown;
    Serve(rig.routes, Method::kGet, path + "?name=" + name, {}, shown);
    std::string read(kFirstStartBytes.size() + 1, '\0');
    Check(shown.answer.Status() == 200 && shown.answer.Source() != nullptr && rig.machine.asked == "first-start-file:" + name && shown.Has("Content-Type: text/plain; charset=utf-8") &&
              shown.Has("Content-Length: " + std::to_string(kFirstStartBytes.size())),
          kName, "each of the four files is answered as plain text of its size");
    Check(shown.answer.Source()->Read(0, read) == kFirstStartBytes.size() && read.substr(0, kFirstStartBytes.size()) == kFirstStartBytes, kName, "which reads the file's bytes");
    shown.answer.Source()->Release();
  }
  Served decoded;
  Serve(rig.routes, Method::kGet, path + "?name=user%2Ddata", {}, decoded);
  Check(decoded.answer.Status() == 200 && rig.machine.asked == "first-start-file:user-data", kName, "the name is decoded as a form writes it");
  decoded.answer.Source()->Release();
  const std::array<std::string_view, 9> others{"name=", "name=config.txt", "name=%2Fuser-data", "name=..%2Fuser-data", "name=User-Data", "name=user-data.old", "name=previously.password", "name=wifi.txt", "name=disks%2Fuser-data"};
  for (const std::string_view query : others) {
    Check(RefusedUnasked(rig, Method::kGet, path + "?" + std::string(query), {}, 400, "test.first-start-file-name"), kName,
          "an empty name, a path, another case and any other file of the card are refused, and the card never hears of them");
  }
  const std::array<std::string_view, 4> other_queries{"", "file=user-data", "name=user-data&name=cmdline.txt", "id=1&name=user-data"};
  for (const std::string_view query : other_queries) {
    Check(RefusedUnasked(rig, Method::kGet, path + "?" + std::string(query), {}, 400, "test.first-start-file-query"), kName, "no name, another key and a second parameter are refused");
  }
  Check(RefusedUnasked(rig, Method::kGet, path + "?name=user-data", "x", 400, "test.first-start-file-query"), kName, "a read with a body is refused");
  rig.machine.first_start_file_held = false;
  Check(RefusedByMachine(rig, Method::kGet, path + "?name=network-config", 404, "test.no-first-start-file"), kName, "a file the card does not hold is not found");
  Rig busy;
  std::array<Served, prvsly::admin::kBodiesPerConnection> held{};
  for (Served &served : held) {
    Serve(busy.routes, Method::kGet, path + "?name=cmdline.txt", {}, served);
  }
  Check(held.back().answer.Status() == 200 && RefusedByMachine(busy, Method::kGet, path + "?name=cmdline.txt", 503, prvsly::admin::kReasonBodiesBusy), kName,
        "a read while every body of the machine is lent is busy");
}

void TestReplacingAFirstStartFile() {
  Rig rig;
  const std::string path = "/api/test/first-start-file";
  for (const prvsly::FirstStartFilePlace &place : prvsly::kFirstStartFiles) {
    const std::string name(prvsly::FirstStartFileName(place.file));
    Served replaced;
    Serve(rig.routes, Method::kPost, path + "?name=" + name, kFirstStartBytes, replaced);
    Check(replaced.answer.Status() == 200 && replaced.Has("{\"ok\":true}") && rig.machine.asked == "replace-first-start-file:" + name && rig.machine.first_start_written == kFirstStartBytes, kName,
          "a new text for each of the four files goes to the machine whole, and is answered ok");
  }
  Served emptied;
  Serve(rig.routes, Method::kPost, path + "?name=cmdline.txt", {}, emptied);
  Check(emptied.answer.Status() == 200 && rig.machine.asked == "replace-first-start-file:cmdline.txt" && rig.machine.first_start_written == std::string(), kName, "an empty body writes an empty file");
  const std::string largest(prvsly::kFirstStartFileBytesMax, '#');
  Served at_the_limit;
  Serve(rig.routes, Method::kPost, path + "?name=user-data", largest, at_the_limit);
  Check(at_the_limit.answer.Status() == 200 && rig.machine.first_start_written == largest, kName, "a file of the most bytes is taken");
  Check(RefusedUnasked(rig, Method::kPost, path + "?name=user-data", largest + "#", 413, prvsly::admin::kReasonTooLarge), kName, "a file of one byte more is too large, and the card never hears of it");
  Check(RefusedUnasked(rig, Method::kPost, path + "?name=config.txt", kFirstStartBytes, 400, "test.first-start-file-name"), kName, "a name that is none of the four is refused, and nothing is written");
  Check(RefusedUnasked(rig, Method::kPost, path, kFirstStartBytes, 400, "test.first-start-file-query"), kName, "a replacement without a name is refused");
  Check(RefusedUnasked(rig, Method::kPost, path + "?name=user-data&name=cmdline.txt", kFirstStartBytes, 400, "test.first-start-file-query"), kName, "and one with a second parameter");
  rig.machine.first_start_reply = {.status = 503, .text = "test.first-start-file-not-written\n"};
  Served refused;
  Serve(rig.routes, Method::kPost, path + "?name=user-data", kFirstStartBytes, refused);
  Check(refused.answer.Status() == 503 && refused.answer.Reason() == "test.first-start-file-not-written", kName, "a file the card could not write is refused with the machine's reason");
}

void TestRemovingAFirstStartFile() {
  Rig rig;
  const std::string path = "/api/test/remove-first-start-file";
  Check(rig.routes.AccessOf(Method::kPost, path) == RouteAccess::kSession && rig.routes.AccessOf(Method::kGet, path) == RouteAccess::kNone, kName,
        "removing a file of a card's first start is for a session, with POST only");
  for (const prvsly::FirstStartFilePlace &place : prvsly::kFirstStartFiles) {
    const std::string name(prvsly::FirstStartFileName(place.file));
    Served removed;
    Serve(rig.routes, Method::kPost, path + "?name=" + name, {}, removed);
    Check(removed.answer.Status() == 200 && removed.Has("{\"ok\":true}") && rig.machine.asked == "remove-first-start-file:" + name, kName,
          "each of the four files goes to the machine, and its removal is answered ok");
  }
  Check(RefusedUnasked(rig, Method::kPost, path + "?name=config.txt", {}, 400, "test.first-start-file-name"), kName, "a name that is none of the four is refused, and nothing is removed");
  Check(RefusedUnasked(rig, Method::kPost, path + "?name=..%2Fprevious.cfg", {}, 400, "test.first-start-file-name"), kName, "a path to another file neither");
  Check(RefusedUnasked(rig, Method::kPost, path, {}, 400, "test.first-start-file-query"), kName, "a removal without a name is refused");
  Check(RefusedUnasked(rig, Method::kPost, path + "?name=user-data", "x", 400, "test.first-start-file-query"), kName, "a removal with a body is refused");
  rig.machine.first_start_reply = {.status = 503, .text = "test.first-start-file-not-removed\n"};
  Check(RefusedByMachine(rig, Method::kPost, path + "?name=previously.cfg", 503, "test.first-start-file-not-removed"), kName, "a file the card would not remove is refused with the machine's reason");
}

void TestStartingAProfile() {
  Rig rig;
  const std::string start = "/api/test/profile-start";
  Served bare;
  Serve(rig.routes, Method::kPost, start, {}, bare);
  Check(bare.answer.Status() == 200 && bare.Has("{\"ok\":true}") && rig.machine.asked == "profile-start" && rig.machine.period_asked == prvsly::profiler::kPeriodDefaultUs, kName,
        "a start with no query asks the machine for the default period and is answered ok");
  const std::array<std::pair<std::string_view, std::uint32_t>, 4> periods{
      {{"250", 250}, {"100", prvsly::profiler::kPeriodMinUs}, {"100000", prvsly::profiler::kPeriodMaxUs}, {"000100", prvsly::profiler::kPeriodMinUs}}};
  for (const auto &[text, period] : periods) {
    Served started;
    Serve(rig.routes, Method::kPost, start + "?period_us=" + std::string(text), {}, started);
    Check(started.answer.Status() == 200 && rig.machine.period_asked == period, kName, "a period from the shortest to the longest, in up to six digits, goes to the machine");
  }
  const std::array<std::string_view, 12> not_periods{"period_us",        "period_us=",      "period_us=99",   "period_us=100001", "period_us=0000100", "period_us=0x3E8",
                                                     "period_us=-250",   "period_us=+250",  "period_us=2.5",  "period_us=25o",    "period_us=250%20",  "period_us=%32%35%30"};
  for (const std::string_view query : not_periods) {
    Check(RefusedUnasked(rig, Method::kPost, start + "?" + std::string(query), {}, 400, "test.profile-period"), kName,
          "a period that is not one to six decimal digits of a number in the range is refused, and nothing starts");
  }
  const std::array<std::string_view, 5> other_queries{"period=250", "Period_us=250", "period_us=250&period_us=300", "period_us=250&id=1", "id=1&period_us=250"};
  for (const std::string_view query : other_queries) {
    Check(RefusedUnasked(rig, Method::kPost, start + "?" + std::string(query), {}, 400, "test.profile-query"), kName,
          "another key, a second parameter and a repeated period are refused, and nothing starts");
  }
  Check(RefusedUnasked(rig, Method::kPost, start, "{}", 400, "test.profile-body"), kName, "a start with a body is refused, and nothing starts");
  rig.machine.start_outcome = ProfileStart::kRecording;
  Check(RefusedByMachine(rig, Method::kPost, start, 409, "test.profile-recording"), kName, "a start while a recording runs is a conflict");
  rig.machine.start_outcome = ProfileStart::kBadPeriod;
  Check(RefusedByMachine(rig, Method::kPost, start, 400, "test.profile-period"), kName, "a period the machine does not sample at is refused as no period");
  rig.machine.start_outcome = ProfileStart::kNoMemory;
  Check(RefusedByMachine(rig, Method::kPost, start, 503, "test.profile-no-memory"), kName, "a start the machine has no memory for says so");
  rig.machine.start_outcome = ProfileStart::kCoreSilent;
  Check(RefusedByMachine(rig, Method::kPost, start, 503, "test.profile-core-silent"), kName, "a start a core did not answer says so");
}

void TestStoppingAProfile() {
  Rig rig;
  const std::string stop = "/api/test/profile-stop";
  Served stopped;
  Serve(rig.routes, Method::kPost, stop, {}, stopped);
  Check(stopped.answer.Status() == 200 && rig.machine.asked == "profile-stop" &&
            stopped.Has(R"({"period_us":250,"seconds_held":12.346,"bytes":4096,"cores":[{"bytes_written":1024,"records_overwritten":0},{"bytes_written":2048,"records_overwritten":7}]})"),
        kName, "a stop answers the period, the seconds held to a millisecond, the recording's size, and the figures of each core the machine has");
  Check(RefusedUnasked(rig, Method::kPost, stop + "?period_us=250", {}, 400, "test.profile-query"), kName, "a stop with a query is refused, and nothing stops");
  Check(RefusedUnasked(rig, Method::kPost, stop, "{}", 400, "test.profile-body"), kName, "a stop with a body is refused, and nothing stops");
  rig.machine.stopped = {};
  Check(RefusedByMachine(rig, Method::kPost, stop, 409, "test.profile-not-recording"), kName, "a stop while no recording runs is a conflict");
  rig.machine.stopped.outcome = ProfileStop::kCoreSilent;
  Check(RefusedByMachine(rig, Method::kPost, stop, 503, "test.profile-core-silent"), kName, "a stop a core did not answer says so");
}

void TestDownloadingAProfile() {
  Rig rig;
  const std::string profile = "/api/test/profile";
  const std::string expected = rig.machine.ProfileBytes();
  Served shown;
  Serve(rig.routes, Method::kGet, profile, {}, shown);
  Check(shown.answer.Status() == 200 && shown.answer.Source() != nullptr && rig.machine.asked == "profile", kName, "the stopped recording is answered as a body");
  Check(shown.Has("Content-Type: application/octet-stream") && shown.Has("Content-Length: " + std::to_string(expected.size())) && shown.Has("Cache-Control: no-store"), kName,
        "of bytes, of its length, and never stored");
  std::string read(expected.size() + 1, '\0');
  Check(shown.answer.Source()->Read(0, read) == expected.size() && read.substr(0, expected.size()) == expected, kName, "which reads the header and then the core's records");
  Check(RefusedUnasked(rig, Method::kGet, profile, {}, 503, prvsly::admin::kReasonBodiesBusy), kName, "a second download while one goes out is busy");
  Check(RefusedUnasked(rig, Method::kPost, "/api/test/profile-start", {}, 409, "test.profile-downloading"), kName,
        "no profile starts while a download reads the records it would write over");
  shown.answer.Source()->Release();
  Served started;
  Serve(rig.routes, Method::kPost, "/api/test/profile-start", {}, started);
  Check(started.answer.Status() == 200 && rig.machine.asked == "profile-start", kName, "once the download is done, a profile starts");
  Check(RefusedUnasked(rig, Method::kGet, profile + "?core=0", {}, 400, "test.profile-query"), kName, "a download with a query is refused");
  Check(RefusedUnasked(rig, Method::kGet, profile, "{}", 400, "test.profile-body"), kName, "a download with a body is refused");
  rig.machine.open_outcome = ProfileOpen::kRecording;
  Check(RefusedByMachine(rig, Method::kGet, profile, 409, "test.profile-recording"), kName, "a download while a recording runs is a conflict");
  rig.machine.open_outcome = ProfileOpen::kNone;
  Check(RefusedByMachine(rig, Method::kGet, profile, 404, "test.no-profile"), kName, "a download before the first recording finds none");
  rig.machine.open_outcome = ProfileOpen::kOpened;
  Served again;
  Serve(rig.routes, Method::kGet, profile, {}, again);
  Check(again.answer.Status() == 200 && again.answer.Source() != nullptr, kName, "a download the machine refused holds no body back from the next one");
}

/** @brief What a hold's route is tested with: its path, what the machine records of it, its range and its reasons. */
struct HoldRoute {
  std::string path;                                ///< The route's path.
  std::string asked;                               ///< What the machine records as `asked` for a call of the hold.
  std::uint32_t ms_min = 0;                        ///< The shortest hold the route takes; `0` by default.
  std::uint32_t ms_max = 0;                        ///< The longest hold the route takes; `0` by default.
  std::string reason_query;                        ///< The reason of a request the route does not take.
  std::string reason_ms;                           ///< The reason of an `ms` that is no such number.
  std::string reason_pending;                      ///< The reason of a hold while the one before is not taken; empty for a hold that is never pending.
  bool FakeMachine::*taken = nullptr;              ///< The fake's flag of whether a hold is taken: `hold_taken` or `log_hold_taken`; null for a hold that is never pending.
  std::uint32_t FakeMachine::*asked_ms = nullptr;  ///< The fake's record of the last hold's milliseconds: `hold_asked`, `log_hold_asked` or `admin_hold_asked`.
};

/**
 * @brief Tests a route that holds something for `ms` milliseconds: the lengths it takes, the lengths and queries it refuses, and a hold the machine has not taken yet where it has a `taken` flag.
 * @param route The route and what it is tested against.
 */
void TestHolding(const HoldRoute &route) {
  Rig rig;
  const std::string &hold = route.path;
  const std::string longest = std::to_string(route.ms_max);
  const std::array<std::pair<std::string, std::uint32_t>, 4> lengths{{{"250", 250}, {"1", route.ms_min}, {longest, route.ms_max}, {"0001", route.ms_min}}};
  for (const auto &[text, ms] : lengths) {
    Served held;
    Serve(rig.routes, Method::kPost, hold + "?ms=" + text, {}, held);
    Check(held.answer.Status() == 200 && held.Has("{\"ok\":true}") && rig.machine.asked == route.asked && rig.machine.*route.asked_ms == ms, kName,
          "a hold from the shortest to the longest, in up to as many digits as the longest, goes to the machine and is answered ok");
  }
  const std::string too_long = "ms=" + std::string(longest.size(), '0') + "1";
  const std::string over = "ms=" + std::to_string(route.ms_max + 1);
  const std::array<std::string_view, 10> not_lengths{"ms", "ms=", "ms=0", over, too_long, "ms=-5", "ms=+5", "ms=0x10", "ms=1.5", "ms=%35"};
  for (const std::string_view query : not_lengths) {
    Check(RefusedUnasked(rig, Method::kPost, hold + "?" + std::string(query), {}, 400, route.reason_ms), kName,
          "a length that is not up to as many decimal digits as the longest, of a number in the range, is refused, and nothing is held");
  }
  const std::array<std::string_view, 4> other_queries{"Ms=5", "period_us=5", "ms=5&ms=6", "id=1&ms=5"};
  for (const std::string_view query : other_queries) {
    Check(RefusedUnasked(rig, Method::kPost, hold + "?" + std::string(query), {}, 400, route.reason_query), kName,
          "another key and a second parameter are refused, and nothing is held");
  }
  Check(RefusedUnasked(rig, Method::kPost, hold, {}, 400, route.reason_query), kName, "a hold without a length is refused");
  Check(RefusedUnasked(rig, Method::kPost, hold + "?ms=5", "{}", 400, route.reason_query), kName, "a hold with a body is refused");
  if (route.taken != nullptr) {
    rig.machine.*route.taken = false;
    Check(RefusedByMachine(rig, Method::kPost, hold + "?ms=5", 409, route.reason_pending), kName, "a hold while the one before is not taken yet is a conflict");
  }
}

void TestHoldingTheCard() {
  TestHolding({.path = "/api/test/card-hold",
               .asked = "card-hold",
               .ms_min = prvsly::admin::kCardHoldMsMin,
               .ms_max = prvsly::admin::kCardHoldMsMax,
               .reason_query = "test.card-hold-query",
               .reason_ms = "test.card-hold-ms",
               .reason_pending = "test.card-hold-pending",
               .taken = &FakeMachine::hold_taken,
               .asked_ms = &FakeMachine::hold_asked});
}

void TestHoldingTheLog() {
  TestHolding({.path = "/api/test/log-hold",
               .asked = "log-hold",
               .ms_min = prvsly::admin::kLogHoldMsMin,
               .ms_max = prvsly::admin::kLogHoldMsMax,
               .reason_query = "test.log-hold-query",
               .reason_ms = "test.log-hold-ms",
               .reason_pending = "test.log-hold-pending",
               .taken = &FakeMachine::log_hold_taken,
               .asked_ms = &FakeMachine::log_hold_asked});
}

void TestHoldingTheAdmin() {
  TestHolding({.path = "/api/test/admin-hold",
               .asked = "admin-hold",
               .ms_min = prvsly::admin::kAdminHoldMsMin,
               .ms_max = prvsly::admin::kAdminHoldMsMax,
               .reason_query = "test.admin-hold-query",
               .reason_ms = "test.admin-hold-ms",
               .asked_ms = &FakeMachine::admin_hold_asked});
}

void TestRestartingWithTheStartsKept() {
  Rig rig;
  const std::string path = "/api/test/restart-keeping-starts";
  Check(rig.routes.AccessOf(Method::kPost, path) == RouteAccess::kSession && rig.routes.AccessOf(Method::kGet, path) == RouteAccess::kNone, kName,
        "a restart that keeps the start counter is for a session, with POST only");
  rig.machine.starts = 2;
  Served restarted;
  Serve(rig.routes, Method::kPost, path, {}, restarted);
  Check(restarted.answer.Status() == 200 && restarted.Has(R"({"starts":2})") && rig.machine.asked == "keep-starts", kName,
        "the machine keeps the counter, and the answer is the count it holds before the restart");
  Check(restarted.answer.PowerRequested() == prvsly::admin::PowerAction::kRestart && restarted.Has("Connection: close"), kName,
        "the machine restarts once the answer is out, the NeXT asked to switch itself off first, as POST /api/reboot does");
  for (const auto &[target, piece] : std::array<std::pair<std::string, std::string_view>, 2>{{{path + "?starts=2", {}}, {path, "{}"}}}) {
    Check(RefusedUnasked(rig, Method::kPost, target, piece, 400, "test.restart-keeping-starts-query"), kName, "a query or a body is refused, and the counter stays as it was");
    Served refused;
    Serve(rig.routes, Method::kPost, target, piece, refused);
    Check(!refused.answer.PowerRequested().has_value(), kName, "and nothing restarts");
  }
}

/** @brief The test routes behind the frame and a session, so two connections can ask them at once. */
struct FramedRig {
  prvsly::admin::Rig rig;             ///< The frame and everything behind it.
  FakeMachine machine;                ///< The machine the routes drive.
  TestRoutes routes{machine};         ///< The routes.
  prvsly::admin::RigRequest request;  ///< A GET from a signed-in browser, of the route the test sets.

  /** @brief The routes in place of the rig's own, large screens and logs, and a session. */
  FramedRig() {
    rig.route_sets.at(0) = &routes;
    machine.SetLarge();
    request.cookie = prvsly::admin::CookieOf(rig.OpenSession());
  }

  /**
   * @brief Two GETs of one route at once (`TwoAnswersAtOnce()`).
   * @param target The route.
   * @return The answers to the first and to the second.
   */
  std::array<prvsly::admin::Reply, 2> TwoAtOnce(std::string_view target) {
    request.target = std::string(target);
    return prvsly::admin::TwoAnswersAtOnce(*rig.frame, request, request);
  }
};

void TestTwoScreensAtOnceEachGetTheirOwn() {
  FramedRig rig;
  const std::array<prvsly::admin::Reply, 2> replies = rig.TwoAtOnce("/api/test/screen");
  Check(replies.at(1).status == 200 && replies.at(1).body == FakeMachine::LargeOf(2), kName, "the screen answered in between is its own");
  Check(replies.at(0).status == 200 && replies.at(0).body == FakeMachine::LargeOf(1), kName, "and the one sent around it is still its own, whole");
}

void TestTwoLogsAtOnceEachGetTheirOwn() {
  FramedRig rig;
  const std::array<prvsly::admin::Reply, 2> replies = rig.TwoAtOnce("/api/test/log");
  Check(replies.at(1).status == 200 && replies.at(1).body == FakeMachine::LargeOf(2), kName, "the log answered in between is the log as it was then");
  Check(replies.at(0).status == 200 && replies.at(0).body == FakeMachine::LargeOf(1), kName, "and the one sent around it is still the log as it was at its own request, whole");
}

void TestOneDownloadOfAProfileAtOnce() {
  FramedRig rig;
  const std::string expected = rig.machine.ProfileBytes();
  const std::array<prvsly::admin::Reply, 2> replies = rig.TwoAtOnce("/api/test/profile");
  Check(replies.at(1).status == 503 && replies.at(1).body.find(prvsly::admin::kReasonBodiesBusy) != std::string::npos, kName,
        "a recording asked for while another connection still reads it is busy");
  Check(replies.at(0).status == 200 && replies.at(0).body == expected, kName, "and the one that reads it gets it whole, through several pieces of its wire");
  const std::array<prvsly::admin::Reply, 2> later = rig.TwoAtOnce("/api/test/profile");
  Check(later.at(0).status == 200 && later.at(0).body == expected, kName, "a connection that has read the recording gives it back for the next download");
}

void TestScreenAndLogWithoutMemory() {
  Rig screen;
  Rig log;
  std::array<char, kBodyBytes> screen_body{};
  std::array<char, kBodyBytes> log_body{};
  Answer refused_screen{screen_body};
  Answer refused_log{log_body};
  prvsly::http::RequestHead screen_head{.path = "/api/test/screen"};
  prvsly::http::RequestHead log_head{.path = "/api/test/log"};
  prvsly::test::SetAllocationFailure(true);
  screen.routes.Handle({.head = &screen_head}, refused_screen);
  log.routes.Handle({.head = &log_head}, refused_log);
  prvsly::test::SetAllocationFailure(false);
  Check(refused_screen.Status() == 503 && refused_screen.Reason() == prvsly::admin::kReasonBodiesBusy && refused_screen.Source() == nullptr, kName,
        "a screen whose body cannot be allocated is 503");
  Check(refused_log.Status() == 503 && refused_log.Reason() == prvsly::admin::kReasonBodiesBusy && refused_log.Source() == nullptr, kName,
        "a log whose body cannot be allocated is 503");
  Answer recovered{screen_body};
  screen.routes.Handle({.head = &screen_head}, recovered);
  Check(recovered.Status() == 200 && recovered.Source() != nullptr, kName, "and a released screen body works once memory is available again");
}

}  // namespace

int main() {
  TestWhichRoutesExist();
  TestStartingAProfile();
  TestStoppingAProfile();
  TestDownloadingAProfile();
  TestOneDownloadOfAProfileAtOnce();
  TestTheScreen();
  TestTheCubeScreen();
  TestKeysTheMouseAndTheCard();
  TestRemovingWifi();
  TestRemovingThePassword();
  TestRemovingADisc();
  TestRemovingASystem();
  TestDigestingASystem();
  TestRemovingABackup();
  TestMakingATestDisk();
  TestReadingTheFirmwareSettings();
  TestReplacingTheFirmwareSettings();
  TestReadingAFirstStartFile();
  TestReplacingAFirstStartFile();
  TestRemovingAFirstStartFile();
  TestHoldingTheCard();
  TestHoldingTheLog();
  TestHoldingTheAdmin();
  TestRestartingWithTheStartsKept();
  TestTheLog();
  TestEveryBodyLentIsBusy();
  TestTheClaimCodeOnTheScreen();
  TestTwoScreensAtOnceEachGetTheirOwn();
  TestTwoLogsAtOnceEachGetTheirOwn();
  TestScreenAndLogWithoutMemory();
  return prvsly::test::Finish();
}
