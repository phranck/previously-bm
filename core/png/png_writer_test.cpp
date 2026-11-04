//
// png_writer_test.cpp
//
// Tests the PNG writer (core/png/png_writer.hpp): its file has the
// signature, an IHDR for eight-bit RGB, one IDAT whose zlib stream inflates
// to every row behind a filter byte of 0, and the IEND, each chunk with the
// CRC the specification asks for; the bound holds for pixels that do not
// compress; the pause comes every 32 rows; and a picture of no size, of the
// wrong number of bytes or too large for its room writes nothing.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/png/png_writer.hpp"
#include "core/testing/check.hpp"

#include <zlib.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace {

using prvsly::png::PngBytesMax;
using prvsly::png::RgbImage;
using prvsly::png::WritePng;
using prvsly::test::Check;

constexpr const char *kName = "png writer";
constexpr int kWidth = 5;                                             ///< The test picture's columns.
constexpr int kHeight = 70;                                           ///< Its rows: more than two pauses' worth.
constexpr std::size_t kRowBytes = kWidth * prvsly::png::kBytesPerPixel;  ///< Its bytes a row.
constexpr std::size_t kHeadBytes = 8 + 8 + 13 + 4;                    ///< The signature and IHDR whole.
constexpr std::uint32_t kNoiseSeed = 12345;                           ///< Where the noise starts.
constexpr std::uint32_t kNoiseMultiplier = 1103515245;                ///< The noise's step, a linear congruential generator's.
constexpr std::uint32_t kNoiseIncrement = 12345;                      ///< And its increment.
constexpr unsigned kNoiseShift = 16;                                  ///< The noise's byte comes from its high half.

/// How often the pause came; `0` at each test's start.
unsigned g_nPauses = 0;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): counted by the pause below

/** @brief A pause that counts. */
void CountPause() { ++g_nPauses; }

/**
 * @brief Pixels of a picture.
 * @param width Its columns.
 * @param height Its rows.
 * @param noise `true` for bytes that do not compress, `false` for a pattern of the place.
 * @return Its bytes.
 */
std::vector<std::uint8_t> Pixels(int width, int height, bool noise) {
  std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * prvsly::png::kBytesPerPixel);
  std::uint32_t state = kNoiseSeed;
  for (std::size_t place = 0; place < pixels.size(); ++place) {
    state = (state * kNoiseMultiplier) + kNoiseIncrement;
    pixels.at(place) = static_cast<std::uint8_t>(noise ? (state >> kNoiseShift) : place);
  }
  return pixels;
}

/**
 * @brief A big-endian word of a file.
 * @param file The file.
 * @param at Where the word starts.
 * @return The word.
 */
std::uint32_t WordAt(const std::vector<std::uint8_t> &file, std::size_t at) {
  return (std::uint32_t{file.at(at)} << 24) | (std::uint32_t{file.at(at + 1)} << 16) | (std::uint32_t{file.at(at + 2)} << 8) | std::uint32_t{file.at(at + 3)};
}

/**
 * @brief Whether a chunk carries its type and the CRC of its type and data.
 * @param file The file.
 * @param at Where the chunk starts, at its length.
 * @param type The type it should have.
 * @return `true` if both hold.
 */
bool ChunkIsWhole(const std::vector<std::uint8_t> &file, std::size_t at, std::string_view type) {
  const std::uint32_t length = WordAt(file, at);
  const std::string_view written(reinterpret_cast<const char *>(file.data() + at + 4), 4);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-bounds-pointer-arithmetic): the test reads the file's bytes as letters
  const uLong crc = crc32(crc32(0, Z_NULL, 0), file.data() + at + 4, 4 + length);  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic): zlib takes a pointer
  return written == type && WordAt(file, at + 8 + length) == crc;
}

/**
 * @brief Writes a picture.
 * @param image The picture.
 * @param room The bytes the writer is given.
 * @return The file, as long as the writer said; empty if it wrote nothing.
 */
std::vector<std::uint8_t> Write(const RgbImage &image, std::size_t room) {
  std::vector<std::uint8_t> file(room);
  file.resize(WritePng(image, file, CountPause));
  return file;
}

void TestTheFileIsAPngOfThePicture() {
  g_nPauses = 0;
  const std::vector<std::uint8_t> pixels = Pixels(kWidth, kHeight, false);
  const std::vector<std::uint8_t> file = Write({.width = kWidth, .height = kHeight, .rgb = pixels}, PngBytesMax(kWidth, kHeight));
  const std::array<std::uint8_t, 8> signature{0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  Check(file.size() > kHeadBytes && std::equal(signature.begin(), signature.end(), file.begin()), kName, "the file begins with the signature");
  Check(WordAt(file, 8) == 13 && ChunkIsWhole(file, 8, "IHDR") && WordAt(file, 16) == kWidth && WordAt(file, 20) == kHeight, kName, "then IHDR with the picture's size and its CRC");
  Check(file.at(24) == 8 && file.at(25) == 2 && file.at(26) == 0 && file.at(27) == 0 && file.at(28) == 0, kName, "eight bits a sample, RGB, deflate, filtered row by row, not interlaced");
  const std::uint32_t data_length = WordAt(file, kHeadBytes);
  Check(ChunkIsWhole(file, kHeadBytes, "IDAT"), kName, "then one IDAT with its CRC");
  const std::size_t end = kHeadBytes + 12 + data_length;
  Check(file.size() == end + 12 && WordAt(file, end) == 0 && ChunkIsWhole(file, end, "IEND"), kName, "and the IEND, with nothing after it");

  std::vector<std::uint8_t> rows(static_cast<std::size_t>(kHeight) * (1 + kRowBytes) + 1);
  uLongf rows_length = rows.size();
  const int inflated = uncompress(rows.data(), &rows_length, file.data() + kHeadBytes + 8, data_length);  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic): zlib takes a pointer
  bool same = inflated == Z_OK && rows_length == rows.size() - 1;
  for (std::size_t row = 0; row < kHeight && same; ++row) {
    const std::size_t at = row * (1 + kRowBytes);
    const std::span<const std::uint8_t> expected = std::span{pixels}.subspan(row * kRowBytes, kRowBytes);
    same = rows.at(at) == 0 && std::equal(expected.begin(), expected.end(), rows.begin() + static_cast<std::ptrdiff_t>(at + 1));
  }
  Check(same, kName, "the IDAT inflates to every row behind a filter byte of 0");
  Check(g_nPauses == kHeight / prvsly::png::kRowsPerPause, kName, "the pause comes every 32 rows");
}

void TestTheBoundHoldsForNoise() {
  const std::vector<std::uint8_t> noise = Pixels(kWidth, kHeight, true);
  const std::size_t bound = PngBytesMax(kWidth, kHeight);
  const std::vector<std::uint8_t> file = Write({.width = kWidth, .height = kHeight, .rgb = noise}, bound);
  Check(!file.empty() && file.size() <= bound, kName, "pixels that do not compress fit the bound");
  Check(Write({.width = kWidth, .height = kHeight, .rgb = noise}, file.size() - 1).empty(), kName, "and a byte less room than the file takes writes nothing");
}

void TestWhatCannotBeWrittenWritesNothing() {
  const std::vector<std::uint8_t> pixels = Pixels(kWidth, kHeight, false);
  const std::size_t room = PngBytesMax(kWidth, kHeight);
  Check(PngBytesMax(0, 1) == 0 && PngBytesMax(1, prvsly::png::kSideMax + 1) == 0 && PngBytesMax(prvsly::png::kSideMax, prvsly::png::kSideMax) > 0, kName,
        "a side of 0 or above the largest has no bound, the largest has one");
  Check(Write({.width = 0, .height = kHeight, .rgb = pixels}, room).empty(), kName, "a picture with no width writes nothing");
  Check(Write({.width = kWidth, .height = kHeight - 1, .rgb = pixels}, room).empty(), kName, "nor one whose pixels are not its size's");
  Check(Write({.width = kWidth, .height = kHeight, .rgb = pixels}, kHeadBytes).empty(), kName, "nor one without room for the chunks");
  g_nPauses = 0;
  std::vector<std::uint8_t> file(room);
  Check(WritePng({.width = kWidth, .height = kHeight, .rgb = pixels}, file, nullptr) > 0 && g_nPauses == 0, kName, "a writer without a pause writes as well");
}

}  // namespace

int main() {
  TestTheFileIsAPngOfThePicture();
  TestTheBoundHoldsForNoise();
  TestWhatCannotBeWrittenWritesNothing();
  return prvsly::test::Finish();
}
