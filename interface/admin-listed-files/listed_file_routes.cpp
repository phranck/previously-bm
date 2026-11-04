/**
 * @file listed_file_routes.cpp
 * @brief The routes that download and upload the files of the list: see `listed_file_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-listed-files/listed_file_routes.hpp"

#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-http/response_head.hpp"

#include <optional>
#include <span>

namespace prvsly::admin {

namespace {

/// What the value of `kDispositionField` begins with, before the file's name: `attachment; filename="`.
constexpr std::string_view kAttachmentStart = "attachment; filename=\"";

/// What it ends with, after the name: `"`. The names of the list's files hold no quote.
constexpr std::string_view kAttachmentEnd = "\"";

}  // namespace

RouteAccess ListedFileRoutes::AccessOf(http::Method method, std::string_view path) const {
  const std::optional<ListedFileEntry> entry = ListedFileAt(path);
  if (!entry) {
    return RouteAccess::kNone;
  }
  const bool download = method == http::Method::kGet;
  const bool upload = method == http::Method::kPost && entry->uploads;
  return download || upload ? RouteAccess::kSession : RouteAccess::kNone;
}

void ListedFileRoutes::Download(const ListedFileEntry &entry, Answer &answer) {
  const ListedFileBody file = m_pStore->Open(entry.file);
  switch (file.opened.outcome) {
    case BodyOpen::kOpened:
      break;
    case BodyOpen::kAbsent:
      answer.Refuse(http::kStatusNotFound, kReasonListedFileUnavailable);
      return;
    case BodyOpen::kBusy:
      answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
      return;
  }
  // The head goes out as the answer is delivered, before the next request is answered, so one text for the field serves every download.
  m_Disposition.assign(kAttachmentStart).append(file.file_name).append(kAttachmentEnd);
  answer.SetSource(*file.opened.body, kDownloadContentType);
  static_cast<void>(answer.AddField(kDispositionField, m_Disposition));  // the first field a route adds always fits
}

void ListedFileRoutes::Upload(const ListedFileEntry &entry, std::string_view body, Answer &answer) {
  if (body.empty()) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  if (body.size() > entry.upload_bytes_max) {
    answer.Refuse(http::kStatusContentTooLarge, kReasonTooLarge);
    return;
  }
  if (!m_pStore->Replace(entry.file, std::span<const char>(body.data(), body.size()))) {
    answer.Refuse(http::kStatusUnavailable, kReasonListedFileNotWritten);
    return;
  }
  answer.Succeed();
}

void ListedFileRoutes::Handle(const Request &request, Answer &answer) {
  // `AccessOf()` named the route, so the path is an entry's.
  const std::optional<ListedFileEntry> entry = ListedFileAt(request.head->path);
  if (!entry) {
    answer.Refuse(http::kStatusNotFound, kReasonNotFound);
    return;
  }
  if (request.head->method == http::Method::kPost) {
    Upload(*entry, request.body, answer);
  } else {
    Download(*entry, answer);
  }
}

}  // namespace prvsly::admin
