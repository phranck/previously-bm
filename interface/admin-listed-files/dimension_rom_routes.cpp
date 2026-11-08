/**
 * @file dimension_rom_routes.cpp
 * @brief The NeXTdimension ROM's metadata and installation: see `dimension_rom_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-listed-files/dimension_rom_routes.hpp"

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
/// The ROM's file name on the card.
constexpr std::string_view kRomFile = "ND_step1_v43.BIN";
/// Its path from the card's root.
constexpr std::string_view kRomPath = "/roms/ND_step1_v43.BIN";
/// The release that supplies the pinned image.
constexpr std::string_view kRomSource = "Previous 4.5 (r1858)";
/// The official release archive that holds the pinned image.
constexpr std::string_view kRomSourceUrl = "https://previous.nextcommunity.net/release/Previous_4.5-macOS-r1858.zip";
/// The pinned image's digest.
constexpr std::string_view kRomSha256 = "46dea61c6c5278ad324c7a804a792f163e79bdf5a2ecc3c02d058f2d1605cb92";
/// The ROM's download route.
constexpr std::string_view kRomDownload = "/api/file/dimension-rom";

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
  JsonBody *body = m_pBodies->Take();
  if (body == nullptr) {
    answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
    return;
  }
  json::Writer &out = body->Begin();
  out.BeginObject();
  out.Key("name");
  out.String("NeXTdimension ROM");
  out.Key("file");
  out.String(kRomFile);
  out.Key("path");
  out.String(kRomPath);
  out.Key("bytes");
  out.Integer(static_cast<std::int64_t>(kDimensionRomBytes));
  out.Key("sha256");
  out.String(kRomSha256);
  out.Key("source");
  out.String(kRomSource);
  out.Key("source_url");
  out.String(kRomSourceUrl);
  out.Key("download");
  out.String(kRomDownload);
  out.Key("present");
  out.Bool(present);
  out.EndObject();
  if (!body->Finish()) {
    body->Release();
    answer.Refuse(http::kStatusServerError, kReasonServerError);
    return;
  }
  answer.SetSource(*body, kJsonContentType);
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
