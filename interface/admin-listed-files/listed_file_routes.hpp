/**
 * @file listed_file_routes.hpp
 * @brief The routes that download and upload the files of the list (`listed_files.hpp`).
 *
 * `GET /api/file/<entry>` sends the entry's file as a download, and
 * `POST /api/file/<entry>` replaces it with the request's body. Both need a
 * session. The frame has already checked `Host`, `Origin` and the size of the
 * body, and refused a body over `kBodyBytesMax` with `413`. A path that names
 * no entry, and a `POST` for an entry that takes no upload, is a route nobody
 * has, which the frame answers `404`. Pure, so `listed_file_routes_test.cpp`
 * tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_LISTED_FILES_LISTED_FILE_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_LISTED_FILES_LISTED_FILE_ROUTES_HPP_

#include "interface/admin-frame/answer.hpp"
#include "interface/admin-frame/request.hpp"
#include "interface/admin-frame/routes.hpp"
#include "interface/admin-http/request_head.hpp"
#include "interface/admin-listed-files/listed_file_store.hpp"
#include "interface/admin-listed-files/listed_files.hpp"

#include <string>
#include <string_view>

namespace prvsly::admin {

/// An entry's file is not on the card or cannot be opened: answered `404`.
inline constexpr std::string_view kReasonListedFileUnavailable = "file.unavailable";

/// An upload could not be written, and the file is as it was: answered `503`.
inline constexpr std::string_view kReasonListedFileNotWritten = "file.not-written";

/// The content type of a download: `application/octet-stream`, so the browser keeps the file and shows nothing of it.
inline constexpr std::string_view kDownloadContentType = "application/octet-stream";

/// The field that tells the browser to keep a download under the file's own name: `Content-Disposition`.
inline constexpr std::string_view kDispositionField = "Content-Disposition";

/** @brief The routes of the list. */
class ListedFileRoutes final : public Routes {
public:
  /**
   * @brief Routes over a store.
   * @param store Where the files are kept; it outlives the routes.
   */
  explicit ListedFileRoutes(ListedFileStore &store) : m_pStore(&store) {}

  /**
   * @brief Whether the set has a route.
   * @param method The request's method.
   * @param path The request's path without its query.
   * @return `kSession` for `GET` of an entry's route and for `POST` of the route of an entry that takes uploads; `kNone` for any other.
   */
  [[nodiscard]] RouteAccess AccessOf(http::Method method, std::string_view path) const override;

  /**
   * @brief Answers a download or an upload.
   * @param request The request, for a route `AccessOf()` named.
   * @param answer Where the answer goes.
   */
  void Handle(const Request &request, Answer &answer) override;

private:
  /**
   * @brief Sends an entry's file.
   * @param entry The entry.
   * @param answer The file with `kDownloadContentType` and `kDispositionField`; `404` with `kReasonListedFileUnavailable` if the store cannot open it, and `503` with `kReasonBodiesBusy` if every body the store lends is still being sent.
   */
  void Download(const ListedFileEntry &entry, Answer &answer);

  /**
   * @brief Replaces an entry's file with the request's body.
   * @param entry The entry, one that takes uploads.
   * @param body The request's body, the whole new file.
   * @param answer `{"ok":true}`; `400` with `kReasonUnreadable` for an empty body, `413` with `kReasonTooLarge` for one over the entry's `upload_bytes_max`, and `503` with `kReasonListedFileNotWritten` if the store could not write it.
   */
  void Upload(const ListedFileEntry &entry, std::string_view body, Answer &answer);

  ListedFileStore *m_pStore;  ///< Where the files are kept; never null.
  std::string m_Disposition;  ///< The value of `kDispositionField` of the download being answered, which outlives the answer's `Write()`; the head is written before the next request is answered, so one serves them all. Empty at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_LISTED_FILES_LISTED_FILE_ROUTES_HPP_
