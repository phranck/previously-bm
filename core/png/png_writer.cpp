/**
 * @file png_writer.cpp
 * @brief A picture of RGB pixels written as a PNG file: see `png_writer.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/png/png_writer.hpp"

#include "core/memory/span_at.hpp"

#include <zlib.h>

#include <algorithm>
#include <array>
#include <limits>
#include <string_view>

namespace prvsly::png {

namespace {

/// How every PNG begins, from the specification, section 5.2.
constexpr std::array<std::uint8_t, 8> kSignature{0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
/// The bytes of a chunk's length, its type and its CRC: `4` each.
constexpr std::size_t kWordBytes = 4;
/// What a chunk takes besides its data: its length, its type and its CRC, `12` bytes.
constexpr std::size_t kChunkFrameBytes = 3 * kWordBytes;
/// The bytes of `IHDR`'s data: `13`, the width, the height and five single bytes.
constexpr std::size_t kHeaderDataBytes = 13;
/// What a PNG takes besides the compressed pixels: the signature, `IHDR` whole, `IDAT`'s frame and `IEND` whole, `57` bytes.
constexpr std::size_t kFixedBytes = kSignature.size() + kChunkFrameBytes + kHeaderDataBytes + kChunkFrameBytes + kChunkFrameBytes;
/// The type of the header chunk: `"IHDR"`.
constexpr std::string_view kTypeHeader = "IHDR";
/// The type of the chunk with the compressed pixels: `"IDAT"`.
constexpr std::string_view kTypeData = "IDAT";
/// The type of the chunk that ends the file: `"IEND"`.
constexpr std::string_view kTypeEnd = "IEND";
/// `IHDR`'s bit depth: `8` bits a sample.
constexpr std::uint8_t kBitDepth = 8;
/// `IHDR`'s colour type: `2`, RGB without alpha.
constexpr std::uint8_t kColourTypeRgb = 2;
/// `IHDR`'s compression method, filter method and interlace method: `0` each, deflate, adaptive filtering and none.
constexpr std::uint8_t kMethodZero = 0;
/// The filter byte in front of every row: `0`, none, so the row's bytes are the pixels as they are.
constexpr std::array<std::uint8_t, 1> kFilterNone{0};
/// The most bytes a chunk's data may have: `2147483647`, from the specification, section 5.3.
constexpr std::uint64_t kChunkBytesMax = 0x7FFFFFFF;
/// How far each byte of a word is shifted, the most significant first: PNG's words are big-endian.
constexpr std::array<unsigned, kWordBytes> kWordShifts{24, 16, 8, 0};
/// The low eight bits of a word.
constexpr std::uint32_t kByteMask = 0xFF;

/**
 * @brief Whether a side can be written.
 * @param side The columns or rows.
 * @return `true` from `1` to `kSideMax`.
 */
bool SideFits(int side) { return side >= 1 && side <= kSideMax; }

/**
 * @brief The bytes of one row as it is compressed: its filter byte and its pixels.
 * @param width The columns, from `1` to `kSideMax`.
 * @return `1` plus `kBytesPerPixel` a column.
 */
std::size_t RowBytes(int width) { return kFilterNone.size() + (static_cast<std::size_t>(width) * kBytesPerPixel); }

/**
 * @brief Writes a big-endian word.
 * @param out Where it goes: its first `kWordBytes` bytes.
 * @param value The word.
 */
void PutWord(std::span<std::uint8_t> out, std::uint32_t value) {
  for (std::size_t index = 0; index < kWordBytes; ++index) {
    At(out, index) = static_cast<std::uint8_t>((value >> At(std::span{kWordShifts}, index)) & kByteMask);
  }
}

/**
 * @brief Writes a chunk's length and type, and leaves room for its data.
 * @param out Where the chunk starts.
 * @param type Its type, `kWordBytes` letters.
 * @param length Its data's bytes, at most `kChunkBytesMax`.
 */
void PutChunkHead(std::span<std::uint8_t> out, std::string_view type, std::uint32_t length) {
  PutWord(out, length);
  std::ranges::transform(type, out.subspan(kWordBytes, kWordBytes).begin(), [](char letter) { return static_cast<std::uint8_t>(letter); });
}

/**
 * @brief Writes a chunk's CRC after its data: CRC-32 over its type and data, as zlib computes it.
 * @param chunk The chunk from its length on, its data written and room for the CRC after it.
 * @param length Its data's bytes.
 */
void PutChunkCrc(std::span<std::uint8_t> chunk, std::size_t length) {
  const std::span<const std::uint8_t> covered = chunk.subspan(kWordBytes, kWordBytes + length);
  const uLong crc = crc32(crc32(0, Z_NULL, 0), covered.data(), static_cast<uInt>(covered.size()));
  PutWord(chunk.subspan(kWordBytes + kWordBytes + length), static_cast<std::uint32_t>(crc));
}

/**
 * @brief Compresses bytes into a stream that goes on.
 * @param stream zlib's stream, its output set.
 * @param bytes The bytes.
 * @return `true` once zlib took all of them.
 */
bool Feed(z_stream &stream, std::span<const std::uint8_t> bytes) {
  // zlib reads through a pointer that is not const, and never writes through it.
  stream.next_in = const_cast<Bytef *>(bytes.data());  // NOLINT(cppcoreguidelines-pro-type-const-cast): zlib's next_in, which it only reads
  stream.avail_in = static_cast<uInt>(bytes.size());
  return deflate(&stream, Z_NO_FLUSH) == Z_OK && stream.avail_in == 0;
}

/**
 * @brief Compresses every row of a picture, each after its filter byte.
 * @param image The picture, its size checked.
 * @param out Where the compressed bytes go.
 * @param pause Called every `kRowsPerPause` rows; `nullptr` for none.
 * @return The compressed bytes written; `0` if they do not fit @p out or zlib fails.
 */
std::size_t Compress(const RgbImage &image, std::span<std::uint8_t> out, Pause pause) {
  z_stream stream{};
  if (deflateInit_(&stream, kCompressionLevel, ZLIB_VERSION, static_cast<int>(sizeof(z_stream))) != Z_OK) {
    return 0;
  }
  stream.next_out = out.data();
  stream.avail_out = static_cast<uInt>(std::min<std::size_t>(out.size(), std::numeric_limits<uInt>::max()));
  const std::size_t row_pixels = RowBytes(image.width) - kFilterNone.size();
  bool fed = true;
  for (int row = 0; row < image.height && fed; ++row) {
    fed = Feed(stream, kFilterNone) && Feed(stream, image.rgb.subspan(static_cast<std::size_t>(row) * row_pixels, row_pixels));
    if (pause != nullptr && (row + 1) % kRowsPerPause == 0) {
      pause();
    }
  }
  const bool finished = fed && deflate(&stream, Z_FINISH) == Z_STREAM_END;
  const std::size_t written = stream.total_out;
  deflateEnd(&stream);
  return finished ? written : 0;
}

}  // namespace

std::size_t PngBytesMax(int width, int height) {
  if (!SideFits(width) || !SideFits(height)) {
    return 0;
  }
  return kFixedBytes + compressBound(static_cast<uLong>(static_cast<std::size_t>(height) * RowBytes(width)));
}

std::size_t WritePng(const RgbImage &image, std::span<std::uint8_t> out, Pause pause) {
  if (!SideFits(image.width) || !SideFits(image.height) ||
      image.rgb.size() != static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height) * kBytesPerPixel || out.size() < kFixedBytes) {
    return 0;
  }
  std::ranges::copy(kSignature, out.begin());
  const std::span<std::uint8_t> header = out.subspan(kSignature.size());
  PutChunkHead(header, kTypeHeader, kHeaderDataBytes);
  const std::span<std::uint8_t> fields = header.subspan(kWordBytes + kWordBytes, kHeaderDataBytes);
  PutWord(fields, static_cast<std::uint32_t>(image.width));
  PutWord(fields.subspan(kWordBytes), static_cast<std::uint32_t>(image.height));
  const std::array<std::uint8_t, kHeaderDataBytes - (2 * kWordBytes)> methods{kBitDepth, kColourTypeRgb, kMethodZero, kMethodZero, kMethodZero};
  std::ranges::copy(methods, fields.subspan(2 * kWordBytes).begin());
  PutChunkCrc(header, kHeaderDataBytes);

  const std::span<std::uint8_t> data = header.subspan(kChunkFrameBytes + kHeaderDataBytes);
  const std::size_t room = out.size() - kFixedBytes;
  const std::size_t compressed = Compress(image, data.subspan(kWordBytes + kWordBytes, room), pause);
  if (compressed == 0 || compressed > kChunkBytesMax) {
    return 0;
  }
  PutChunkHead(data, kTypeData, static_cast<std::uint32_t>(compressed));
  PutChunkCrc(data, compressed);

  const std::span<std::uint8_t> end = data.subspan(kChunkFrameBytes + compressed);
  PutChunkHead(end, kTypeEnd, 0);
  PutChunkCrc(end, 0);
  return out.size() - end.size() + kChunkFrameBytes;
}

}  // namespace prvsly::png
