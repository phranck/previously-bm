/**
 * @file response_reader.hpp
 * @brief Reads an HTTP/1.1 response as it arrives: its head, then its body by its length, in chunks, or up to the end of the connection.
 *
 * The HTTPS client (`fetch.hpp`) hands every byte it receives to one reader
 * per request. The head is read first, at most `kResponseHeadBytesMax`
 * bytes, and gives the status, the `Location` of a redirect and the body's
 * framing. The body then goes to a `BodySink` piece by piece, so a
 * download never has to fit in memory. What arrives is a third party's,
 * so the reader is strict where a lenient one is led astray: a status line
 * that is not `HTTP/1.0` or `HTTP/1.1` and three digits, a line not ended
 * by CR LF or holding a control character, a header name that is no token,
 * a folded line, two `Content-Length` values that differ, any
 * `Transfer-Encoding` but one `chunked`, a head with both, a chunk size
 * that is not hexadecimal, and a chunk not ended by CR LF all break the
 * response. A `1xx`, `204` or `304` response has no body. Pure, so
 * `response_reader_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FETCH_RESPONSE_READER_HPP_
#define PRVSLY_INTERFACE_ADMIN_FETCH_RESPONSE_READER_HPP_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace prvsly::fetch {

/// The most bytes of a response's head, status line and headers and the blank line after them: `16384`. A longer head breaks the response.
inline constexpr std::size_t kResponseHeadBytesMax = 16384;

/// The most bytes of a chunk's size line, the size and its extensions without the CR LF: `256`. A longer line breaks the response.
inline constexpr std::size_t kChunkLineBytesMax = 256;

/// The most hexadecimal digits of a chunk's size: `15`, so the size stays below `2^60` bytes. More break the response.
inline constexpr std::size_t kChunkSizeDigitsMax = 15;

/// The most digits of a `Content-Length`: `18`, so the length stays below `10^18` bytes. More break the response.
inline constexpr std::size_t kContentLengthDigitsMax = 18;

/** @brief Where the body of a response goes, piece by piece. */
class BodySink {
public:
  BodySink() = default;
  BodySink(const BodySink &) = delete;
  BodySink &operator=(const BodySink &) = delete;
  BodySink(BodySink &&) = delete;
  BodySink &operator=(BodySink &&) = delete;
  virtual ~BodySink() = default;

  /**
   * @brief Takes the next piece of the body.
   * @param piece One or more bytes, in the order they arrived, without the chunked framing.
   * @return `true` to go on; `false` to stop, which ends the response as `BodyProgress::kStopped`.
   */
  virtual bool Take(std::span<const std::uint8_t> piece) = 0;
};

/// How far a response's head is.
enum class HeadProgress : std::uint8_t {
  kMore,    ///< More bytes are needed; nothing is wrong yet. The default.
  kWhole,   ///< The head is whole and read: the status and the framing are known.
  kBroken,  ///< The head is no response this reads, or longer than `kResponseHeadBytesMax`.
};

/** @brief What `ResponseReader::TakeHead()` made of the bytes it was handed. */
struct HeadStep {
  HeadProgress progress = HeadProgress::kMore;  ///< How far the head is; `kMore` by default.
  std::size_t used = 0;                         ///< How many of the bytes handed in belong to the head; the rest, for `kWhole`, are the body's start. `0` by default.
};

/// How far a response's body is.
enum class BodyProgress : std::uint8_t {
  kMore,     ///< More bytes are needed. The default.
  kWhole,    ///< The body is whole; bytes after it are left alone.
  kBroken,   ///< The body's framing is wrong, or the connection ended before the body did.
  kStopped,  ///< The sink asked to stop.
};

/** @brief Reads one response, the head first and then the body. */
class ResponseReader {
public:
  /**
   * @brief Takes received bytes for the head.
   * @param received The bytes received since the last call, the first from the response's start.
   * @return `kMore` with every byte used while the head is not whole; `kWhole` with the bytes of the head that ended in @p received; `kBroken` when the head is wrong.
   */
  [[nodiscard]] HeadStep TakeHead(std::span<const std::uint8_t> received);

  /**
   * @brief Takes received bytes for the body, after `TakeHead()` gave `kWhole`.
   * @param received The bytes after the head, in the order they arrived, the first call with those `TakeHead()` did not use.
   * @param sink Where the body's bytes go.
   * @return How far the body is after them.
   */
  [[nodiscard]] BodyProgress TakeBody(std::span<const std::uint8_t> received, BodySink &sink);

  /**
   * @brief Says how far the body is now that the connection ended.
   * @return `kWhole` for a body that ends with the connection, and for one already whole; `kBroken` for any other.
   */
  [[nodiscard]] BodyProgress Closed() const;

  /**
   * @brief The response's status.
   * @return From `100` to `999` once the head is whole; `0` before.
   */
  [[nodiscard]] int Status() const { return m_nStatus; }

  /**
   * @brief Where a redirect sends the request.
   * @return The first `Location` header's value without blanks at its ends; empty where the head has none or is not whole.
   */
  [[nodiscard]] std::string_view Location() const { return m_Location; }

  /**
   * @brief The body's length as the head gives it.
   * @return The `Content-Length` of a head without `Transfer-Encoding`; none for a chunked body, one that ends with the connection, and before the head is whole.
   */
  [[nodiscard]] std::optional<std::uint64_t> ContentLength() const { return m_Framing == Framing::kLength ? std::optional<std::uint64_t>{m_nLength} : std::nullopt; }

private:
  /// How the body's end is known.
  enum class Framing : std::uint8_t {
    kUntilClose,  ///< The body ends with the connection; the default, and what a head without a length or `Transfer-Encoding` gives.
    kLength,      ///< The body is `Content-Length` bytes.
    kChunked,     ///< The body comes in chunks, ended by one of size `0` and the trailers.
  };

  /// Where a chunked body is.
  enum class ChunkPart : std::uint8_t {
    kSizeLine,  ///< In a chunk's size line; the default.
    kData,      ///< In a chunk's data.
    kDataEnd,   ///< In the CR LF after a chunk's data.
    kTrailers,  ///< In the trailers after the last chunk.
  };

  /**
   * @brief Reads the head once it is whole.
   * @param head The head up to and with its blank line.
   * @return `true` where it is a response this reads.
   */
  bool ReadHead(std::string_view head);

  /**
   * @brief Takes bytes of a chunked body.
   * @param received The bytes.
   * @param sink Where the data go.
   * @return How far the body is after them.
   */
  BodyProgress TakeChunked(std::span<const std::uint8_t> received, BodySink &sink);

  /**
   * @brief Ends a chunk's size line, held in `m_Line` without its LF.
   * @return `true` where the line is a size and its extensions ended by CR, which sets `m_nRemaining` and the next part.
   */
  bool EndSizeLine();

  /**
   * @brief Ends a line of the trailers, held in `m_Line` without its LF.
   * @return `kWhole` for the blank line that ends them, `kMore` for a field, `kBroken` for a line not ended by CR LF.
   */
  BodyProgress EndTrailerLine();

  std::string m_Head{};                          ///< The head received so far; empty at the start.
  std::string m_Line{};                          ///< The chunk size line or trailer line received so far; empty at the start.
  std::string m_Location{};                      ///< The first `Location` header's value; empty at the start and without one.
  int m_nStatus = 0;                             ///< The status, from `100` to `999` once the head is read; `0` before.
  Framing m_Framing = Framing::kUntilClose;      ///< How the body ends; `kUntilClose` until the head says otherwise.
  ChunkPart m_ChunkPart = ChunkPart::kSizeLine;  ///< Where a chunked body is; `kSizeLine` at the start.
  std::uint64_t m_nLength = 0;                   ///< The `Content-Length` of a body by length; `0` at the start and for any other.
  std::uint64_t m_nRemaining = 0;                ///< The bytes left of a body by length, or of a chunk's data; `0` at the start.
  std::size_t m_nDataEndSeen = 0;                ///< How many bytes of the CR LF after a chunk arrived, `0` or `1`; `0` at the start.
  std::size_t m_nTrailerBytes = 0;               ///< How many bytes of trailers arrived, at most `kResponseHeadBytesMax`; `0` at the start.
  bool m_bWhole = false;                         ///< Whether the body is whole; `false` at the start.
};

}  // namespace prvsly::fetch

#endif  // PRVSLY_INTERFACE_ADMIN_FETCH_RESPONSE_READER_HPP_
