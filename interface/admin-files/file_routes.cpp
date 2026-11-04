/**
 * @file file_routes.cpp
 * @brief The routes that serve the interface's files: see `file_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-files/file_routes.hpp"

#include "core/text/trim.hpp"
#include "interface/admin-frame/reasons.hpp"

#include <algorithm>

namespace prvsly::admin {

namespace {

constexpr std::string_view kPathRoot = "/";                          ///< The route of the page a browser opens first.
constexpr std::string_view kPathIndex = "/index.html";               ///< The file the route `/` names.
constexpr std::string_view kHeaderIfNoneMatch = "if-none-match";     ///< The request header that lists the tags a browser holds.
constexpr std::string_view kNameEtag = "ETag";                       ///< The field that gives a file's tag.
constexpr std::string_view kTagSeparator = ",";                      ///< Between the tags of `If-None-Match`.
constexpr std::string_view kTagBlanks = " \t";                       ///< The blanks around a tag in the list.
constexpr std::string_view kAnyTag = "*";                            ///< The list that holds every file.
constexpr std::string_view kWeakMark = "W/";                         ///< Before a tag that matches by content only; the match here is the same.
constexpr std::string_view kDocumentType = "text/html";              ///< What the content type of a document starts with.
constexpr std::string_view kNameContentPolicy = "Content-Security-Policy-Report-Only";  ///< The field that names what a document may load; the browser reports what it would refuse and refuses nothing.
constexpr std::string_view kNameReferrerPolicy = "Referrer-Policy";  ///< The field that keeps the address of the page from going with its requests.
constexpr std::string_view kReferrerPolicy = "no-referrer";          ///< Nothing about the page is sent to another address.
/// What a document may load: its own scripts, styles, pictures, faces, sounds and calls, a picture the page makes itself (`blob:`), and the inline styles of its markup. It may not be framed, and it takes no base address or form.
constexpr std::string_view kContentPolicy =
    "default-src 'none'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' blob:; font-src 'self'; media-src 'self'; connect-src 'self'; "
    "base-uri 'none'; form-action 'none'; frame-ancestors 'none'";

}  // namespace

const BuiltFile *FindFile(std::span<const BuiltFile> files, std::string_view path) {
  const std::string_view route = path == kPathRoot ? kPathIndex : path;
  const auto found = std::ranges::find(files, route, &BuiltFile::Path);
  return found == files.end() ? nullptr : &*found;
}

bool TagsHold(std::string_view tags, std::string_view etag) {  // NOLINT(bugprone-easily-swappable-parameters): the list a browser sent and the file's tag, in the order of the question
  while (!tags.empty()) {
    const std::size_t end = std::min(tags.find(kTagSeparator), tags.size());
    std::string_view tag = TrimmedText(tags.substr(0, end), kTagBlanks);
    tags.remove_prefix(std::min(end + kTagSeparator.size(), tags.size()));
    if (tag == kAnyTag) {
      return true;
    }
    if (tag.starts_with(kWeakMark)) {
      tag.remove_prefix(kWeakMark.size());
    }
    if (tag == etag) {
      return true;
    }
  }
  return false;
}

RouteAccess FileRoutes::AccessOf(http::Method method, std::string_view path) const {
  return method == http::Method::kGet && FindFile(m_Files, path) != nullptr ? RouteAccess::kPublic : RouteAccess::kNone;
}

void FileRoutes::Handle(const Request &request, Answer &answer) {
  const BuiltFile *file = FindFile(m_Files, request.head->path);
  if (file == nullptr) {
    answer.Refuse(http::kStatusNotFound, kReasonNotFound);
    return;
  }
  answer.SetCacheControl(file->CacheControl());
  (void)answer.AddField(kNameEtag, file->Etag());
  if (TagsHold(request.head->Header(kHeaderIfNoneMatch).value_or(std::string_view{}), file->Etag())) {
    answer.NotModified();
    return;
  }
  answer.SetSource(*file, file->ContentType());
  if (file->ContentType().starts_with(kDocumentType)) {
    (void)answer.AddField(kNameContentPolicy, kContentPolicy);
    (void)answer.AddField(kNameReferrerPolicy, kReferrerPolicy);
  }
}

}  // namespace prvsly::admin
