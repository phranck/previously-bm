/**
 * @file file_routes.hpp
 * @brief The routes that serve the interface's files.
 *
 * A file is served to anybody who reaches the admin, since the page that asks
 * for the password has to load first. Only the routes of the table exist: `/`
 * is `/index.html`, and a path with `..`, an escape or any other name finds
 * nothing and is `404`, as the frame answers a route nobody has. A browser
 * that holds a file sends its tag, and gets `304` with no body. A document
 * carries the browser protections the interface needs and the policy that
 * lets only its own files load.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FILES_FILE_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_FILES_FILE_ROUTES_HPP_

#include "interface/admin-files/built_file.hpp"
#include "interface/admin-frame/routes.hpp"

#include <span>
#include <string_view>

namespace prvsly::admin {

/**
 * @brief The file a route names.
 * @param files The table.
 * @param path The request's path without its query; `/` names `/index.html`.
 * @return The file, or `nullptr` if the table has none for the route.
 */
[[nodiscard]] const BuiltFile *FindFile(std::span<const BuiltFile> files, std::string_view path);

/**
 * @brief Whether a browser holds the file.
 * @param tags The value of `If-None-Match`: tags separated by commas, each with or without the weak mark `W/`, or `*`.
 * @param etag The file's tag in quotes.
 * @return `true` if the list names the tag or is `*`.
 */
[[nodiscard]] bool TagsHold(std::string_view tags, std::string_view etag);

/** @brief The files of a table as routes. */
class FileRoutes final : public Routes {
public:
  /**
   * @brief Routes over a table.
   * @param files The files; they outlive the routes.
   */
  explicit FileRoutes(std::span<const BuiltFile> files) : m_Files(files) {}

  /**
   * @brief Which routes the set has.
   * @param method The method.
   * @param path The path.
   * @return `kPublic` for a `GET` of a file in the table; `kNone` for anything else.
   */
  [[nodiscard]] RouteAccess AccessOf(http::Method method, std::string_view path) const override;

  /**
   * @brief Answers a request for a file of the table.
   * @param request The request.
   * @param answer Where the answer goes: the file with its type, tag and cache control, or `304` if the browser holds it.
   */
  void Handle(const Request &request, Answer &answer) override;

private:
  std::span<const BuiltFile> m_Files;  ///< The table; empty by default.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FILES_FILE_ROUTES_HPP_
