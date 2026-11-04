/**
 * @file request_head.hpp
 * @brief The one parser every HTTP request's head goes through.
 *
 * It reads the request line and the headers of a request from the bytes
 * received so far, and says whether the head is whole, not yet whole, or
 * refused, with the status the refusal is answered with. It is strict where
 * lenient parsers cause trouble: a bare CR or LF, a NUL or another control
 * character, a folded line, a blank before the colon, a second `Host`, a
 * `Content-Length` that is not one to ten digits or that appears twice with
 * two values, and any `Transfer-Encoding`. The head's views point into the
 * bytes received. Pure, so `request_head_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_HTTP_REQUEST_HEAD_HPP_
#define PRVSLY_INTERFACE_ADMIN_HTTP_REQUEST_HEAD_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace prvsly::http {

/// The most bytes of a request line: `2048`. A longer one is answered `414`.
inline constexpr std::size_t kRequestLineBytesMax = 2048;

/// The most bytes of a head, request line and headers and the blank line
/// after them: `8192`. A longer one is answered `431`.
inline constexpr std::size_t kHeadBytesMax = 8192;

/// The most header lines in a head: `64`. More are answered `431`.
inline constexpr std::size_t kHeaderCountMax = 64;

/// The most digits of a `Content-Length`: `10`. A length with more, or with
/// anything but digits, is answered `400`.
inline constexpr std::size_t kContentLengthDigitsMax = 10;

/// The status of a head that is badly formed: `400`.
inline constexpr int kStatusBadRequest = 400;

/// The status of a request line that is too long: `414`.
inline constexpr int kStatusUriTooLong = 414;

/// The status of a head that is too large or has too many headers: `431`.
inline constexpr int kStatusHeadersTooLarge = 431;

/// The status of a method the server does not know, and of any
/// `Transfer-Encoding`: `501`.
inline constexpr int kStatusNotImplemented = 501;

/// The status of an HTTP version the server does not speak: `505`.
inline constexpr int kStatusVersionNotSupported = 505;

/// The methods the server answers.
enum class Method : std::uint8_t {
  kGet,   ///< `GET`; the default.
  kPost,  ///< `POST`.
};

/**
 * @brief The name of a method as a request writes it.
 * @param method Any method.
 * @return `GET` or `POST`.
 */
[[nodiscard]] std::string_view MethodName(Method method);

/// The HTTP versions the server speaks.
enum class Version : std::uint8_t {
  kHttp10,  ///< `HTTP/1.0`: the connection ends after the answer.
  kHttp11,  ///< `HTTP/1.1`; the default.
};

/** @brief One header line: its name and its value without the blanks around it. */
struct HeaderField {
  std::string_view name;   ///< As written, any case; empty by default.
  std::string_view value;  ///< Without blanks at its ends; empty by default.
};

/** @brief A request's head, read. */
struct RequestHead {
  Method method = Method::kGet;       ///< The method; `kGet` by default.
  Version version = Version::kHttp11;  ///< The version; `kHttp11` by default.
  std::string_view target;            ///< The request target as written, `/` first; empty by default.
  std::string_view path;              ///< The target up to a `?`, not decoded; empty by default.
  std::string_view query;             ///< The target after the first `?`, not decoded; empty without one and by default.
  std::string_view host;              ///< The value of the one `Host` header; empty by default.
  /// The one `Content-Length`, from `0` to `9999999999`; none if the head has
  /// none, and by default.
  std::optional<std::uint64_t> content_length;
  /// Whether the connection stays open after the answer: `true` for HTTP/1.1
  /// without `Connection: close`; `false` for HTTP/1.0 and by close. `true`
  /// by default.
  bool keeps_alive = true;
  std::array<HeaderField, kHeaderCountMax> headers{};  ///< The header lines in order; the first `header_count` are set.
  std::size_t header_count = 0;                        ///< How many header lines there are; `0` by default.

  /**
   * @brief The first header with a name.
   * @param name The name, in any case.
   * @return Its value, or `std::nullopt` if there is no such header.
   */
  [[nodiscard]] std::optional<std::string_view> Header(std::string_view name) const;
};

/// How far a head is.
enum class HeadState : std::uint8_t {
  kComplete,    ///< The head is whole and read; `RequestHead` is set.
  kIncomplete,  ///< More bytes are needed; nothing is wrong yet.
  kRefused,     ///< The head is wrong; the answer carries `HeadResult::status` and the connection ends.
};

/** @brief What `ParseRequestHead()` found. */
struct HeadResult {
  HeadState state = HeadState::kIncomplete;  ///< How far the head is; `kIncomplete` by default.
  int status = 0;                            ///< For `kRefused`: `400`, `414`, `431`, `501` or `505`; `0` by default and otherwise.
  std::size_t length = 0;                    ///< For `kComplete`: the head's bytes up to and with the blank line; `0` by default and otherwise.
};

/**
 * @brief Reads the head of a request.
 * @param received The bytes received so far, from the start of the request;
 *        a body or the next request may follow the head.
 * @param head Set when the head is whole; reset otherwise.
 * @return Whether the head is whole, not yet whole or refused.
 */
[[nodiscard]] HeadResult ParseRequestHead(std::string_view received, RequestHead &head);

}  // namespace prvsly::http

#endif  // PRVSLY_INTERFACE_ADMIN_HTTP_REQUEST_HEAD_HPP_
