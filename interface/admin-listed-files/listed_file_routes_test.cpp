/**
 * @file listed_file_routes_test.cpp
 * @brief Tests the routes of the list (`listed_file_routes.hpp`) through the frame and through a connection: who may use them, that nothing off the list is served or replaced, the password file and the kernels least of all, the download, the upload and its ceilings, and that an upload cut off leaves the old file.
 *
 * The files are kept in memory (`MemoryListedFileStore`); the frame is the
 * rig's (`frame_rig.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/settings/settings_table.hpp"
#include "core/testing/allocation_failure.hpp"
#include "core/testing/check.hpp"
#include "interface/admin-frame/connection.hpp"
#include "interface/admin-frame/frame_rig.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-frame/request.hpp"
#include "interface/admin-listed-files/listed_file_routes.hpp"
#include "interface/admin-listed-files/listed_files.hpp"
#include "interface/admin-listed-files/memory_listed_file_store.hpp"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::Connection;
using prvsly::admin::CookieOf;
using prvsly::admin::DroppedLog;
using prvsly::admin::kWireBytesMax;
using prvsly::admin::TwoAnswersAtOnce;
using prvsly::admin::kBodyBytesMax;
using prvsly::admin::kBodySeconds;
using prvsly::admin::ListedFile;
using prvsly::admin::ListedFileRoutes;
using prvsly::admin::MemoryListedFileStore;
using prvsly::admin::ReadReply;
using prvsly::admin::Reply;
using prvsly::admin::Rig;
using prvsly::admin::RigGet;
using prvsly::admin::RigPost;
using prvsly::admin::RigRequest;
using prvsly::admin::RigSent;
using prvsly::admin::SendThrough;
using prvsly::admin::TextOf;
using prvsly::admin::TrueIn;
using prvsly::test::Check;

constexpr const char *kName = "listed file routes";
constexpr std::string_view kSettingsRoute = "/api/file/settings";
constexpr std::string_view kWifiRoute = "/api/file/wifi";
constexpr std::string_view kLogRoute = "/api/file/log";
constexpr std::string_view kOlderLogRoute = "/api/file/log-older";
constexpr std::string_view kOlderLogText = "kernel: the boot before\n";
constexpr std::string_view kDimensionRomRoute = "/api/file/dimension-rom";
constexpr std::string_view kRomText = "a NeXTdimension ROM";  // stands in for the ROM's bytes
constexpr std::string_view kOldSettings = "network=wifi\r\nadmin=1\r\n";
constexpr std::string_view kNewSettings = "network=ethernet\r\nadmin=1\r\n";
constexpr std::string_view kLogText = "kernel: Previously started\n";
constexpr std::string_view kAPasswordLine = "scrypt$16384$8$1$salt$hash";  // what an upload meant to replace the password file would carry
constexpr double kStart = 100.0;      // when the connection of the cut-off upload is accepted
constexpr double kJustAfter = 0.5;    // seconds past a deadline
constexpr std::string_view kHeadEnd = "\r\n\r\n";

/// The routes that name no entry: the password file, the start counter, the sessions a restart keeps, and the kernels by name and by path, the `/api/fs/` download and upload with the password file, and paths that only look like an entry's.
constexpr std::string_view kOffTheList[] = {
    "/api/file/previously.password",
    "/api/file//previously.password",
    "/api/file/%2Fpreviously.password",
    "/api/file/..%2Fpreviously.password",
    "/api/file/../previously.password",
    "/api/file/previously-pi4.img",
    "/api/file/previously-pi5.img",
    "/api/file/config.txt",
    "/api/file/previously-admin.starts",
    "/api/file/previously-admin.sessions",
    "/api/file/",
    "/api/file",
    "/api/file/settings/",
    "/api/file/Settings",
    "/api/file/settings%00",
    "/api/file/settings.cfg",
    "/api/fs/download?volume=SD&path=/previously.password",
    "/api/fs/upload?volume=SD&path=/previously.password",
};

/** @brief The frame over the routes of the list, with every file of the list there but the Wi-Fi settings. */
struct ListedRig {
  Rig rig;                         ///< The frame and everything behind it.
  MemoryListedFileStore store;     ///< The files.
  ListedFileRoutes routes{store};  ///< The routes under test.
  std::string session;             ///< A cookie of a signed-in browser.

  /** @brief The routes in place of the rig's own, the files, and a session. */
  ListedRig() {
    rig.route_sets.at(0) = &routes;
    store.files[ListedFile::kSettings] = std::string(kOldSettings);
    store.files[ListedFile::kEmulatorConfig] = "[ConfigInfo]\n";
    store.files[ListedFile::kSavedMachines] = "[]";
    store.files[ListedFile::kLog] = std::string(kLogText);
    session = CookieOf(rig.OpenSession());
  }

  /** @brief Sends a request, and fails the test if the parser does not read the test's own head. @param request The request. @return What came back. */
  RigSent Send(const RigRequest &request) {
    RigSent sent = SendThrough(rig, request);
    Check(sent.parsed, kName, "the test's own request is a head the parser reads");
    return sent;
  }

  /** @brief A GET from a signed-in browser. @param target The path. @return The answer. */
  RigSent Get(std::string_view target) {
    RigRequest request = RigGet(target);
    request.cookie = session;
    return Send(request);
  }

  /** @brief A POST from the page, signed in. @param target The path. @param body The body. @return The answer. */
  RigSent Post(std::string_view target, std::string_view body) { return Send(RigPost(target, body, session)); }

  /** @brief The settings file as the store holds it. @return Its text. */
  [[nodiscard]] std::string Settings() const { return store.files.at(ListedFile::kSettings); }
};

/** @brief The reason of an answer. @param sent The answer. @return Its `reason`. */
std::string ReasonOf(const RigSent &sent) { return TextOf(sent.reply.body, "reason"); }

void TestEveryRouteNeedsASession() {
  ListedRig rig;
  for (const std::string_view target : {"/api/file/settings", "/api/file/emulator-config", "/api/file/saved-machines", "/api/file/wifi", "/api/file/log", "/api/file/log-older"}) {
    const RigSent read = rig.Send(RigGet(target));
    Check(read.reply.status == 403 && ReasonOf(read) == prvsly::admin::kReasonPasswordRequired && read.source_body.empty(), kName, "a download without a session is refused");
  }
  const RigSent written = rig.Send(RigPost(kSettingsRoute, kNewSettings));
  Check(written.reply.status == 403 && ReasonOf(written) == prvsly::admin::kReasonPasswordRequired, kName, "and so is an upload");
  Check(rig.store.opens == 0 && rig.store.replaces == 0 && rig.Settings() == kOldSettings, kName, "before the store is asked anything");
}

void TestTheChecksComeBeforeTheRoutes() {
  ListedRig rig;
  RigRequest foreign = RigPost(kSettingsRoute, kNewSettings, rig.session);
  foreign.origin = "http://somewhere.else";
  const RigSent from_elsewhere = rig.Send(foreign);
  Check(from_elsewhere.reply.status == 403 && ReasonOf(from_elsewhere) == prvsly::admin::kReasonAnotherOrigin, kName, "an upload from another page is refused");
  RigRequest rebound = RigGet(kSettingsRoute, "evil.example:8810");
  rebound.cookie = rig.session;
  const RigSent misdirected = rig.Send(rebound);
  Check(misdirected.reply.status == 421 && misdirected.source_body.empty(), kName, "a download under another name is misdirected");
  Check(rig.store.opens == 0 && rig.store.replaces == 0 && rig.Settings() == kOldSettings, kName, "and neither reaches the store");
}

void TestADownloadIsTheWholeFile() {
  ListedRig rig;
  const RigSent sent = rig.Get(kSettingsRoute);
  Check(sent.reply.status == 200 && sent.source_body == kOldSettings, kName, "a download is the file's bytes");
  Check(sent.reply.HeadHas("Content-Type: application/octet-stream") && sent.reply.HeadHas("Content-Disposition: attachment; filename=\"settings\"") &&
            sent.reply.HeadHas("Cache-Control: no-store"),
        kName, "kept by the browser under the file's name, and not cached");
  const RigSent log = rig.Get(kLogRoute);
  Check(log.reply.status == 200 && log.source_body == kLogText, kName, "the log is downloaded too");
}

void TestAMissingFileIsNotFound() {
  ListedRig rig;
  const RigSent sent = rig.Get(kWifiRoute);
  Check(sent.reply.status == 404 && ReasonOf(sent) == prvsly::admin::kReasonListedFileUnavailable, kName, "an entry whose file is not there is 404 with why");
}

void TestAnUploadReplacesTheFile() {
  ListedRig rig;
  const RigSent written = rig.Post(kSettingsRoute, kNewSettings);
  Check(written.reply.status == 200 && TrueIn(written.reply.body, "ok") && rig.Settings() == kNewSettings, kName, "an upload replaces the file with the body");
  Check(rig.Get(kSettingsRoute).source_body == kNewSettings, kName, "and the next download is the new file");
  const RigSent wifi = rig.Post(kWifiRoute, "network={\n}\n");
  Check(wifi.reply.status == 200 && rig.store.files.contains(ListedFile::kWifi), kName, "an upload makes a file that was not there");
}

void TestNothingOffTheListIsServedOrReplaced() {
  ListedRig rig;
  for (const std::string_view target : kOffTheList) {
    const RigSent read = rig.Get(target);
    Check(read.reply.status == 404 && read.source_body.empty(), kName, "a download of a route off the list is 404");
    const RigSent written = rig.Post(target, kAPasswordLine);
    Check(written.reply.status == 404, kName, "and so is an upload to it");
  }
  Check(rig.store.opens == 0 && rig.store.replaces == 0 && rig.Settings() == kOldSettings, kName, "and the store is asked nothing");
}

void TestTheLogTakesNoUpload() {
  ListedRig rig;
  const RigSent written = rig.Post(kLogRoute, kNewSettings);
  Check(written.reply.status == 404 && rig.store.replaces == 0 && rig.store.files.at(ListedFile::kLog) == kLogText, kName, "an upload of the log is 404 and the log is as it was");
}

void TestTheOlderLogIsDownloadedAndTakesNoUpload() {
  ListedRig rig;
  rig.store.files[ListedFile::kOlderLog] = std::string(kOlderLogText);
  const RigSent older = rig.Get(kOlderLogRoute);
  Check(older.reply.status == 200 && older.source_body == kOlderLogText, kName, "the older log is downloaded as the file it names");
  const RigSent written = rig.Post(kOlderLogRoute, kNewSettings);
  Check(written.reply.status == 404 && rig.store.replaces == 0 && rig.store.files.at(ListedFile::kOlderLog) == kOlderLogText, kName,
        "an upload of the older log is 404 and the older log is as it was");
}

void TestTheDimensionRomIsDownloadedAndTakesNoUpload() {
  ListedRig rig;
  rig.store.files[ListedFile::kDimensionRom] = std::string(kRomText);
  Check(rig.Get(kDimensionRomRoute).source_body == kRomText, kName, "the NeXTdimension ROM is downloaded");
  const RigSent written = rig.Post(kDimensionRomRoute, kNewSettings);
  Check(written.reply.status == 404 && rig.store.replaces == 0 && rig.store.files.at(ListedFile::kDimensionRom) == kRomText, kName,
        "an upload of the ROM is 404, as a whole ROM is larger than a request carries, and the ROM is as it was");
}

void TestAnAbsentOlderLogIsNotFound() {
  ListedRig rig;
  const RigSent absent = rig.Get(kOlderLogRoute);
  Check(absent.reply.status == 404 && ReasonOf(absent) == prvsly::admin::kReasonListedFileUnavailable, kName,
        "an older log that has not been rotated yet is 404 with why");
}

void TestABodyOverTheCeilingIsTooLarge() {
  ListedRig rig;
  const std::string over(prvsly::kSettingsFileBytesMax + 1, 'x');
  const RigSent refused = rig.Post(kSettingsRoute, over);
  Check(refused.reply.status == 413 && ReasonOf(refused) == prvsly::admin::kReasonTooLarge && rig.store.replaces == 0 && rig.Settings() == kOldSettings, kName,
        "a settings file larger than the kernel reads is 413 and changes nothing");
  const std::string at(prvsly::kSettingsFileBytesMax, 'x');
  Check(rig.Post(kSettingsRoute, at).reply.status == 200 && rig.Settings() == at, kName, "one of exactly the ceiling is taken");
  RigRequest declared = RigPost(kWifiRoute, {}, rig.session);
  declared.declared_length = std::to_string(kBodyBytesMax + 1);
  const RigSent unread = rig.Send(declared);
  Check(unread.reply.status == 413 && ReasonOf(unread) == prvsly::admin::kReasonTooLarge && unread.reply.closing && !rig.store.files.contains(ListedFile::kWifi), kName,
        "a body larger than a request carries is 413 before the route, and the connection ends");
}

void TestAnEmptyBodyIsRefused() {
  ListedRig rig;
  const RigSent refused = rig.Post(kSettingsRoute, {});
  Check(refused.reply.status == 400 && ReasonOf(refused) == prvsly::admin::kReasonUnreadable && rig.store.replaces == 0 && rig.Settings() == kOldSettings, kName,
        "an empty upload is refused, so a file the browser failed to read wipes nothing");
}

void TestAWriteThatFailsLeavesTheOldFile() {
  ListedRig rig;
  rig.store.replace_fails = true;
  const RigSent refused = rig.Post(kSettingsRoute, kNewSettings);
  Check(refused.reply.status == 503 && ReasonOf(refused) == prvsly::admin::kReasonListedFileNotWritten && rig.store.replaces == 1, kName, "a write the card cuts off is 503");
  Check(rig.Get(kSettingsRoute).source_body == kOldSettings, kName, "and the old file is what the next download sends");
}

void TestAnUploadCutOffOnTheWireLeavesTheOldFile() {
  ListedRig rig;
  DroppedLog log;
  const auto link = std::make_unique<Connection>(*rig.rig.frame, log, prvsly::admin::kRigSource, kStart);
  const std::string head = "POST /api/file/settings HTTP/1.1\r\nHost: localhost:8810\r\nOrigin: http://localhost:8810\r\nCookie: " + rig.session +
                           "\r\nContent-Length: " + std::to_string(kNewSettings.size()) + std::string(kHeadEnd);
  const std::string sent = head + std::string(kNewSettings.substr(0, kNewSettings.size() / 2));
  const std::span<char> room = link->Space();
  const std::size_t count = std::min(room.size(), sent.size());
  std::copy_n(sent.begin(), count, room.begin());
  link->Received(count, kStart);
  Check(count == sent.size() && link->Pending().empty(), kName, "half an upload is not answered");
  Check(link->Expired(kStart + kBodySeconds + kJustAfter), kName, "and the connection ends at the body's deadline");
  Check(rig.store.replaces == 0 && rig.Settings() == kOldSettings, kName, "without the store being asked, so the old file stays");
}

/**
 * @brief A file long enough that its download takes more than two pieces of the wire, each byte a function of its place and of the file.
 * @param mark What tells the file apart from another made so.
 * @return The text.
 */
std::string LongFile(char mark) {
  constexpr std::size_t kPiecesOfTheWire = 4;  // more than the two a download has read when the other request comes
  std::string text(kPiecesOfTheWire * kWireBytesMax, mark);
  for (std::size_t place = 0; place < text.size(); place += kWireBytesMax / 2) {
    text.at(place) = static_cast<char>(mark + 1);
  }
  return text;
}

void TestTwoDownloadsAtOnceEachGetTheirOwnFile() {
  ListedRig rig;
  const std::string settings = LongFile('s');
  const std::string machines = LongFile('m');
  rig.store.files[ListedFile::kSettings] = settings;
  rig.store.files[ListedFile::kSavedMachines] = machines;
  RigRequest first = RigGet(kSettingsRoute);
  first.cookie = rig.session;
  RigRequest second = RigGet("/api/file/saved-machines");
  second.cookie = rig.session;
  const std::array<Reply, 2> replies = TwoAnswersAtOnce(*rig.rig.frame, first, second);
  Check(replies.at(1).status == 200 && replies.at(1).body == machines, kName, "the download answered in between is its own file");
  Check(replies.at(0).status == 200 && replies.at(0).body == settings, kName, "and the one sent around it is still its own file, whole");
  Check(rig.store.Lent() == 0, kName, "and both connections gave their bodies back once they were sent");
}

void TestADownloadWithEveryBodyLentIsBusy() {
  ListedRig rig;
  for (std::size_t lent = 0; lent < prvsly::admin::kBodiesPerConnection; ++lent) {
    Check(rig.store.Open(ListedFile::kSettings).opened.outcome == prvsly::admin::BodyOpen::kOpened, kName, "a body is lent to each answer still being sent");
  }
  const RigSent busy = rig.Get(kSettingsRoute);
  Check(busy.reply.status == 503 && ReasonOf(busy) == prvsly::admin::kReasonBodiesBusy && busy.source_body.empty(), kName,
        "with every body lent, a download is 503 and gets no other answer's body");
}

void TestADownloadWithNoMemory() {
  ListedRig rig;
  std::array<char, prvsly::admin::kBodyBytesMax> body{};
  prvsly::admin::Answer refused{body};
  prvsly::http::RequestHead head{.path = kSettingsRoute};
  prvsly::test::SetAllocationFailure(true);
  rig.routes.Handle({.head = &head}, refused);
  prvsly::test::SetAllocationFailure(false);
  Check(refused.Status() == 503 && refused.Reason() == prvsly::admin::kReasonBodiesBusy && refused.Source() == nullptr && rig.store.Lent() == 0, kName,
        "a file whose body cannot be allocated is 503 and releases its lease");
  prvsly::admin::Answer recovered{body};
  rig.routes.Handle({.head = &head}, recovered);
  Check(recovered.Status() == 200 && recovered.Source() != nullptr && rig.store.Lent() == 1, kName, "and a released body works once memory is available again");
  if (recovered.Source() != nullptr) {
    recovered.Source()->Release();
  }
}

void TestAQueryNamesNoFile() {
  ListedRig rig;
  Check(rig.Post("/api/file/settings?name=log", kNewSettings).reply.status == 200 && rig.store.files.at(ListedFile::kLog) == kLogText, kName,
        "a query names nothing: the route alone says which file");
}

}  // namespace

int main() {
  TestEveryRouteNeedsASession();
  TestTheChecksComeBeforeTheRoutes();
  TestADownloadIsTheWholeFile();
  TestAMissingFileIsNotFound();
  TestAnUploadReplacesTheFile();
  TestNothingOffTheListIsServedOrReplaced();
  TestTheLogTakesNoUpload();
  TestTheOlderLogIsDownloadedAndTakesNoUpload();
  TestTheDimensionRomIsDownloadedAndTakesNoUpload();
  TestAnAbsentOlderLogIsNotFound();
  TestABodyOverTheCeilingIsTooLarge();
  TestAnEmptyBodyIsRefused();
  TestAWriteThatFailsLeavesTheOldFile();
  TestAnUploadCutOffOnTheWireLeavesTheOldFile();
  TestTwoDownloadsAtOnceEachGetTheirOwnFile();
  TestADownloadWithEveryBodyLentIsBusy();
  TestADownloadWithNoMemory();
  TestAQueryNamesNoFile();
  return prvsly::test::Finish();
}
