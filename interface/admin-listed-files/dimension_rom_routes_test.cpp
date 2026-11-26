/**
 * @file dimension_rom_routes_test.cpp
 * @brief Tests the NeXTdimension ROM's metadata, installation and download.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-frame/frame_rig.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-listed-files/dimension_rom_routes.hpp"
#include "interface/admin-listed-files/listed_file_routes.hpp"
#include "interface/admin-listed-files/memory_listed_file_store.hpp"
#include "prvsly_dimension_rom.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::CookieOf;
using prvsly::admin::DimensionRomRoutes;
using prvsly::admin::ListedFile;
using prvsly::admin::ListedFileRoutes;
using prvsly::admin::MemoryListedFileStore;
using prvsly::admin::Rig;
using prvsly::admin::RigGet;
using prvsly::admin::RigPost;
using prvsly::admin::RigRequest;
using prvsly::admin::RigSent;
using prvsly::admin::SendThrough;
using prvsly::admin::TextOf;
using prvsly::test::Check;

constexpr const char *kName = "dimension ROM routes";
constexpr std::string_view kMetadata = "/api/dimension-rom";
constexpr std::string_view kDownload = "/api/file/dimension-rom";
constexpr std::string_view kSha256 = "46dea61c6c5278ad324c7a804a792f163e79bdf5a2ecc3c02d058f2d1605cb92";

/** @brief The routes over one in-memory card. */
struct RomRig {
  Rig rig;                                  ///< The frame and everything behind it.
  MemoryListedFileStore store;              ///< The card.
  prvsly::admin::JsonBodies bodies;         ///< The JSON responses available.
  DimensionRomRoutes metadata{store, bodies};  ///< The metadata and installation route.
  ListedFileRoutes files{store};            ///< The file download and upload routes.
  std::string session;                      ///< A signed-in browser's cookie.

  /** @brief Gives the ROM its card path, registers both route sets and opens a session. */
  RomRig() {
    store.paths[ListedFile::kDimensionRom] = prvsly::admin::kDimensionRomPath;
    rig.route_sets.at(0) = &metadata;
    rig.route_sets.at(1) = &files;
    session = CookieOf(rig.OpenSession());
  }

  /** @brief Sends one request and checks its head. @param request The request. @return The answer. */
  RigSent Send(const RigRequest &request) {
    RigSent sent = SendThrough(rig, request);
    Check(sent.parsed, kName, "the test's own request is a head the parser reads");
    return sent;
  }

  /** @brief Sends a signed-in GET. @param path The route. @return The answer. */
  RigSent Get(std::string_view path) {
    RigRequest request = RigGet(path);
    request.cookie = session;
    return Send(request);
  }

  /** @brief Sends a signed-in POST. @param path The route. @param body The body. @return The answer. */
  RigSent Post(std::string_view path, std::string_view body = {}) { return Send(RigPost(path, body, session)); }
};

/** @brief The pinned ROM's bytes. @return The exact image. */
std::string ExpectedRom() { return {prvsly::generated::kDimensionRom, sizeof(prvsly::generated::kDimensionRom) - 1}; }

/** @brief The reason of an answer. @param sent The answer. @return Its reason. */
std::string ReasonOf(const RigSent &sent) { return TextOf(sent.reply.body, "reason"); }

void TestSessionAndMetadata() {
  RomRig rig;
  Check(rig.Send(RigGet(kMetadata)).reply.status == 403 && rig.Send(RigPost(kMetadata)).reply.status == 403, kName, "metadata and installation need a session");
  Check(rig.store.opens == 0 && rig.store.replaces == 0, kName, "an unsigned request never reaches the card");
  const RigSent sent = rig.Get(kMetadata);
  Check(sent.reply.status == 200, kName, "metadata is answered");
  Check(sent.source_body.find("\"name\":\"NeXTdimension ROM\"") != std::string::npos && sent.source_body.find("\"file\":\"ND_step1_v43.BIN\"") != std::string::npos &&
            sent.source_body.find("\"path\":\"/roms/ND_step1_v43.BIN\"") != std::string::npos,
        kName, "the ROM's name and ordered path are stated");
  Check(sent.source_body.find("\"bytes\":131072") != std::string::npos && sent.source_body.find(kSha256) != std::string::npos, kName, "its size and SHA-256 are stated");
  Check(sent.source_body.find("\"source\":\"Previous 4.5 (r1858)\"") != std::string::npos &&
            sent.source_body.find("\"source_url\":\"https://previous.nextcommunity.net/release/Previous_4.5-macOS-r1858.zip\"") != std::string::npos,
        kName, "its source is named with the official release");
  Check(sent.source_body.find("\"download\":\"/api/file/dimension-rom\"") != std::string::npos && sent.source_body.find("\"present\":false") != std::string::npos,
        kName, "the download route and an absent ROM are stated");
}

void TestInstallAndDownload() {
  RomRig rig;
  const RigSent installed = rig.Post(kMetadata);
  Check(installed.reply.status == 200 && installed.source_body.find("\"present\":true") != std::string::npos, kName, "installation reports the ROM present");
  Check(rig.store.replaces == 1 && rig.store.files.at(ListedFile::kDimensionRom) == ExpectedRom(), kName, "installation writes the exact pinned bytes");
  Check(rig.Get(kMetadata).source_body.find("\"present\":true") != std::string::npos, kName, "the next metadata read sees it");
  const RigSent downloaded = rig.Get(kDownload);
  Check(downloaded.reply.status == 200 && downloaded.source_body == ExpectedRom(), kName, "the download is the whole pinned ROM");
  Check(downloaded.reply.HeadHas("Content-Disposition: attachment; filename=\"ND_step1_v43.BIN\""), kName, "the download names the ROM by its file name on the card");
  Check(!downloaded.reply.HeadHas("filename=\"roms/") && !downloaded.reply.HeadHas("filename=\"/"), kName, "and its name holds no folder");
}

void TestFailuresAndInput() {
  RomRig rig;
  rig.store.files[ListedFile::kDimensionRom] = "keep this file";
  rig.store.replace_fails = true;
  const RigSent refused = rig.Post(kMetadata);
  Check(refused.reply.status == 503 && ReasonOf(refused) == prvsly::admin::kReasonListedFileNotWritten && rig.store.files.at(ListedFile::kDimensionRom) == "keep this file",
        kName, "a failed installation leaves the old file alone");
  Check(rig.Post(kMetadata, "x").reply.status == 400 && rig.Get("/api/dimension-rom?x=1").reply.status == 400, kName, "a body or query is refused");
  const std::string whole_rom(prvsly::admin::kDimensionRomBytes, 'x');
  const RigSent whole_upload = rig.Post(kDownload, whole_rom);
  Check(whole_upload.reply.status == 413 && ReasonOf(whole_upload) == prvsly::admin::kReasonTooLarge &&
            rig.store.files.at(ListedFile::kDimensionRom) == "keep this file",
        kName, "an upload of a whole ROM is larger than a request carries, is refused with the frame's reason and changes nothing, so only installation writes the ROM");
  const RigSent small_upload = rig.Post(kDownload, "x");
  Check(small_upload.reply.status == 404 && ReasonOf(small_upload) == prvsly::admin::kReasonNotFound && rig.store.replaces == 1, kName,
        "a small upload to the ROM's download is a route nobody has, and reaches no store");
}

void TestBusyAndAccess() {
  RomRig rig;
  Check(rig.metadata.AccessOf(static_cast<prvsly::http::Method>(99), kMetadata) == prvsly::admin::RouteAccess::kNone &&
            rig.metadata.AccessOf(prvsly::http::Method::kGet, "/api/other") == prvsly::admin::RouteAccess::kNone,
        kName, "another method or path has no route");
  rig.store.files[ListedFile::kDimensionRom] = ExpectedRom();
  std::array<prvsly::admin::ListedFileBody, prvsly::admin::kBodiesPerConnection> held{};
  for (prvsly::admin::ListedFileBody &body : held) {
    body = rig.store.Open(ListedFile::kDimensionRom);
  }
  const RigSent file_busy = rig.Get(kMetadata);
  Check(file_busy.reply.status == 503 && ReasonOf(file_busy) == prvsly::admin::kReasonBodiesBusy && file_busy.source_body.empty(),
        kName, "with every file body lent, metadata is 503");
  for (prvsly::admin::ListedFileBody &body : held) {
    body.opened.body->Release();
  }
  std::array<prvsly::admin::JsonBodies::Lease *, prvsly::admin::kJsonBodiesMax> json_held{};
  for (prvsly::admin::JsonBodies::Lease *&lease : json_held) {
    lease = rig.bodies.Take();
  }
  const RigSent json_busy = rig.Get(kMetadata);
  Check(json_busy.reply.status == 503 && ReasonOf(json_busy) == prvsly::admin::kReasonBodiesBusy && json_busy.source_body.empty(),
        kName, "with every JSON body lent, metadata is 503");
  for (const prvsly::admin::JsonBodies::Lease *lease : json_held) {
    lease->Release();
  }
}

}  // namespace

int main() {
  TestSessionAndMetadata();
  TestInstallAndDownload();
  TestFailuresAndInput();
  TestBusyAndAccess();
  return prvsly::test::Finish();
}
