/**
 * @file dimension_rom_routes.cpp
 * @brief The NeXTdimension ROM's metadata and installation: see `dimension_rom_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-listed-files/dimension_rom_routes.hpp"

#include "core/next/next_folder.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-http/response_head.hpp"
#include "interface/admin-json/json_writer.hpp"
#include "interface/admin-listed-files/listed_file_routes.hpp"
#include "interface/admin-listed-files/listed_files.hpp"
#include "prvsly_dimension_rom.hpp"

#include <span>
#include <string_view>

namespace prvsly::admin {

namespace {

/// The metadata and installation route.
constexpr std::string_view kDimensionRomRoute = "/api/dimension-rom";
/// The ROM's file name on the card, `ND_step1_v43.BIN`: its path's part after the folder, which its download names it by too.
constexpr std::string_view kRomFile = next::FileNameOf(kDimensionRomPath);
/// The release that supplies the pinned image.
constexpr std::string_view kRomSource = "Previous 4.5 (r1858)";
/// The official release archive that holds the pinned image.
constexpr std::string_view kRomSourceUrl = "https://previous.nextcommunity.net/release/Previous_4.5-macOS-r1858.zip";
/// The pinned image's digest.
constexpr std::string_view kRomSha256 = "46dea61c6c5278ad324c7a804a792f163e79bdf5a2ecc3c02d058f2d1605cb92";
/// The ROM's download route.
constexpr std::string_view kRomDownload = "/api/file/dimension-rom";
/// What the metadata calls the ROM.
constexpr std::string_view kRomName = "NeXTdimension ROM";

// The members of the metadata, as the page reads them.
constexpr std::string_view kKeyName = "name";              ///< What the ROM is called.
constexpr std::string_view kKeyFile = "file";              ///< Its file name on the card.
constexpr std::string_view kKeyPath = "path";              ///< Its path from the card's root.
constexpr std::string_view kKeyBytes = "bytes";            ///< How many bytes the pinned image has.
constexpr std::string_view kKeySha256 = "sha256";          ///< The pinned image's digest.
constexpr std::string_view kKeySource = "source";          ///< The release that supplies it.
constexpr std::string_view kKeySourceUrl = "source_url";   ///< The archive that holds it.
constexpr std::string_view kKeyDownload = "download";      ///< Where the ROM is downloaded from the admin.
constexpr std::string_view kKeyPresent = "present";        ///< Whether the ROM is on the card.

}  // namespace

RouteAccess DimensionRomRoutes::AccessOf(http::Method method, std::string_view path) const {
  const bool metadata = method == http::Method::kGet || method == http::Method::kPost;
  return metadata && path == kDimensionRomRoute ? RouteAccess::kSession : RouteAccess::kNone;
}

void DimensionRomRoutes::Show(Answer &answer) {
  const ListedFileBody file = m_pStore->Open(ListedFile::kDimensionRom);
  if (file.opened.outcome == BodyOpen::kBusy) {
    answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
    return;
  }
  const bool present = file.opened.outcome == BodyOpen::kOpened;
  if (present) {
    file.opened.body->Release();
  }
  SendJson(answer, *m_pBodies, [present](json::Writer &out) {
    out.BeginObject();
    out.Key(kKeyName);
    out.String(kRomName);
    out.Key(kKeyFile);
    out.String(kRomFile);
    out.Key(kKeyPath);
    out.String(kDimensionRomPath);
    out.Key(kKeyBytes);
    out.Integer(static_cast<std::int64_t>(kDimensionRomBytes));
    out.Key(kKeySha256);
    out.String(kRomSha256);
    out.Key(kKeySource);
    out.String(kRomSource);
    out.Key(kKeySourceUrl);
    out.String(kRomSourceUrl);
    out.Key(kKeyDownload);
    out.String(kRomDownload);
    out.Key(kKeyPresent);
    out.Bool(present);
    out.EndObject();
  });
}

void DimensionRomRoutes::Handle(const Request &request, Answer &answer) {
  if (!request.head->query.empty() || !request.body.empty()) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  if (request.head->method == http::Method::kPost) {
    const auto image = std::span{prvsly::generated::kDimensionRom}.first(sizeof(prvsly::generated::kDimensionRom) - 1);
    if (!m_pStore->Replace(ListedFile::kDimensionRom, image)) {
      answer.Refuse(http::kStatusUnavailable, kReasonListedFileNotWritten);
      return;
    }
  }
  Show(answer);
}

}  // namespace prvsly::admin
