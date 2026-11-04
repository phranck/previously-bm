/**
 * @file png_writer.hpp
 * @brief A picture of RGB pixels written as a PNG file.
 *
 * The admin hands a picture of the NeXT's screen to the browser this way and
 * keeps it on the card (`interface/admin-emulator/`). A screen is sharp edges
 * and lettering, which a lossy format smears, and a browser reads PNG. The
 * file is the PNG specification's simplest that holds such a picture: one
 * `IHDR` for eight-bit RGB without interlacing, one `IDAT` of zlib's deflate
 * with every row unfiltered, and the `IEND`. zlib is the one in
 * `third_party/zlib`, which the kernel and the desktop simulator already link
 * for Previous; the host tests link the system's.
 *
 * Pure computation, so `png_writer_test.cpp` tests it on the host and reads
 * what it wrote back with zlib's inflate.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PNG_PNG_WRITER_HPP_
#define PRVSLY_CORE_PNG_PNG_WRITER_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly::png {

/// The largest width or height written: `8192`, far above the NeXT's `1120` by `832`, which keeps every size below from overflowing and the `IDAT` chunk below the `2147483647` bytes a chunk may have. A side above it, or below `1`, writes nothing.
inline constexpr int kSideMax = 8192;

/// A pixel's bytes: `3`, its red, green and blue, each from `0` to `255`.
inline constexpr std::size_t kBytesPerPixel = 3;

/// How many rows are compressed between two calls of the writer's pause: `32`. The NeXT's whole screen takes `26` calls, so a caller that lets other tasks run there, as the Pi's admin does, keeps the emulator's frames coming while a picture is written.
inline constexpr int kRowsPerPause = 32;

/// How hard zlib compresses: `1`, its fastest. A NeXT screen is mostly flat areas, which the fastest level already takes to a few percent of their size, and on a Pi 4 every extra level costs the emulator frames.
inline constexpr int kCompressionLevel = 1;

/** @brief A picture of RGB pixels. */
struct RgbImage {
  int width = 0;   ///< Its columns, from `1` to `kSideMax`; `0`, no picture, by default.
  int height = 0;  ///< Its rows, likewise; `0` by default.
  /// Its pixels, `kBytesPerPixel` each, row by row from the top left, `width` times `height` of them; none by default.
  std::span<const std::uint8_t> rgb{};
};

/**
 * @brief Called now and then while a picture is written: every `kRowsPerPause` rows.
 *
 * The Pi's admin lets Circle's other tasks and the emulator run there.
 */
using Pause = void (*)();

/**
 * @brief The most bytes `WritePng()` writes for a size.
 * @param width The columns, from `1` to `kSideMax`.
 * @param height The rows, likewise.
 * @return The PNG's signature and chunks around zlib's bound for the pixels
 *         and a filter byte a row (`compressBound()`); `0` if either side is
 *         outside its range.
 */
[[nodiscard]] std::size_t PngBytesMax(int width, int height);

/**
 * @brief Writes a picture as a PNG.
 * @param image The picture.
 * @param out Where the file goes; `PngBytesMax()` of the picture's size is
 *        always enough.
 * @param pause Called every `kRowsPerPause` rows; `nullptr` for none.
 * @return The bytes written; `0` if a side is outside `1` to `kSideMax`, the
 *         pixels are not `width` times `height` times `kBytesPerPixel` bytes,
 *         @p out is too small, or zlib fails.
 */
[[nodiscard]] std::size_t WritePng(const RgbImage &image, std::span<std::uint8_t> out, Pause pause);

}  // namespace prvsly::png

#endif  // PRVSLY_CORE_PNG_PNG_WRITER_HPP_
