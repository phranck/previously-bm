/**
 * @file built_file.hpp
 * @brief One file of the admin's interface, built into the program: its route, what it is, how a browser keeps it, and its bytes.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FILES_BUILT_FILE_HPP_
#define PRVSLY_INTERFACE_ADMIN_FILES_BUILT_FILE_HPP_

#include "interface/admin-frame/body_source.hpp"

#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::admin {

/** @brief What a browser is told about a file, named field by field so no two of the texts are swapped. */
struct FileInfo {
  std::string_view path{};           ///< The route a browser asks for the file, such as `/parts/dimple.png`; default empty, which no request names.
  std::string_view content_type{};   ///< What the file is, such as `image/png`; default empty.
  std::string_view etag{};           ///< Its tag in quotes, which changes when its bytes do; default empty.
  std::string_view cache_control{};  ///< How long a browser keeps it, such as `no-cache`; default empty.
};

/** @brief A file of the interface, which is its own body: the connection reads it piece by piece. */
class BuiltFile final : public BytesBody {
public:
  /**
   * @brief A file.
   * @param info What a browser is told about it.
   * @param bytes Its bytes, which outlive the file.
   */
  constexpr BuiltFile(const FileInfo &info, std::span<const std::uint8_t> bytes) : BytesBody(bytes), m_Info(info) {}

  /**
   * @brief The route.
   * @return The path a browser asks for the file.
   */
  [[nodiscard]] constexpr std::string_view Path() const { return m_Info.path; }

  /**
   * @brief What the file is.
   * @return Its content type, such as `text/html; charset=utf-8`.
   */
  [[nodiscard]] constexpr std::string_view ContentType() const { return m_Info.content_type; }

  /**
   * @brief The tag a browser holds a copy by.
   * @return The tag in quotes.
   */
  [[nodiscard]] constexpr std::string_view Etag() const { return m_Info.etag; }

  /**
   * @brief How long a browser keeps the file.
   * @return The value of `Cache-Control`.
   */
  [[nodiscard]] constexpr std::string_view CacheControl() const { return m_Info.cache_control; }

private:
  FileInfo m_Info;  ///< What a browser is told about the file.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FILES_BUILT_FILE_HPP_
