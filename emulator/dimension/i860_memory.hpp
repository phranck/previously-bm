/**
 * @file i860_memory.hpp
 * @brief How the i860 core's loads and stores lay out their bytes: words of the bus and of the register file, and the
 *        pages the bus offers in place (`Bus::PlainPage()`, `Bus::VideoPage()`).
 *
 * MAME's decoder reads and writes memory through these (`readmemi_emu()`, `writememi_emu()`, `fp_readmem_emu()` and
 * `fp_writemem_emu()` as `patches/mame-i860/memory_in_place.diff` leaves them), and only `i860.cpp`, which builds that
 * decoder in, includes this header. The register file keeps each floating-point value with its most significant byte
 * first (`NdI860::m_frg`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#pragma once

#include "emulator/dimension/i860.hpp"

#include <array>
#include <bit>
#include <cstdint>

// A word's bytes lie at the shifts and offsets of the i860's and the board's byte layout.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,cppcoreguidelines-pro-bounds-pointer-arithmetic)
namespace prvsly::dimension {

/**
 * @brief Reads four bytes as one word, the first of them its most significant.
 * @param bytes The four bytes.
 * @return The word.
 */
static inline std::uint32_t get_word_msb_first(const std::uint8_t *bytes) {
  return (static_cast<std::uint32_t>(bytes[0]) << 24U) | (static_cast<std::uint32_t>(bytes[1]) << 16U) |
         (static_cast<std::uint32_t>(bytes[2]) << 8U) | static_cast<std::uint32_t>(bytes[3]);
}

/**
 * @brief Writes a word as four bytes, its most significant the first.
 * @param bytes Where the four bytes go.
 * @param word The word.
 */
static inline void put_word_msb_first(std::uint8_t *bytes, std::uint32_t word) {
  bytes[0] = static_cast<std::uint8_t>(word >> 24U);
  bytes[1] = static_cast<std::uint8_t>(word >> 16U);
  bytes[2] = static_cast<std::uint8_t>(word >> 8U);
  bytes[3] = static_cast<std::uint8_t>(word);
}

/**
 * @brief Reads four bytes as one word, the first of them its least significant.
 * @param bytes The four bytes.
 * @return The word.
 */
static inline std::uint32_t get_word_lsb_first(const std::uint8_t *bytes) {
  return static_cast<std::uint32_t>(bytes[0]) | (static_cast<std::uint32_t>(bytes[1]) << 8U) |
         (static_cast<std::uint32_t>(bytes[2]) << 16U) | (static_cast<std::uint32_t>(bytes[3]) << 24U);
}

/**
 * @brief Writes a word as four bytes, its least significant the first.
 * @param bytes Where the four bytes go.
 * @param word The word.
 */
static inline void put_word_lsb_first(std::uint8_t *bytes, std::uint32_t word) {
  bytes[0] = static_cast<std::uint8_t>(word);
  bytes[1] = static_cast<std::uint8_t>(word >> 8U);
  bytes[2] = static_cast<std::uint8_t>(word >> 16U);
  bytes[3] = static_cast<std::uint8_t>(word >> 24U);
}

/**
 * @brief Reverses the order of a word's four bytes.
 * @param word The word.
 * @return The word with its bytes in the opposite order.
 */
static inline std::uint32_t reverse_word(std::uint32_t word) {
  return (word >> 24U) | ((word >> 8U) & 0x0000ff00U) | ((word << 8U) & 0x00ff0000U) | (word << 24U);
}

/**
 * @brief Gives the word the bus takes for four bytes of the register file.
 * @param bytes The bytes, the most significant of their value first.
 * @param big Whether the data is big-endian (EPSR.BE), which leaves the word as it is; little-endian data reverses its
 *        bytes.
 * @return The bus's word.
 */
static inline std::uint32_t get_bus_word(const std::uint8_t *bytes, bool big) {
  const std::uint32_t word = get_word_msb_first(bytes);
  return big ? word : reverse_word(word);
}

/**
 * @brief Writes four bytes of the register file from a word of the bus, the reverse of `get_bus_word()`.
 * @param bytes Where the four bytes go.
 * @param word The bus's word.
 * @param big Whether the data is big-endian (EPSR.BE).
 */
static inline void put_bus_word(std::uint8_t *bytes, std::uint32_t word, bool big) { put_word_msb_first(bytes, big ? word : reverse_word(word)); }

/**
 * @brief Writes eight bytes of the register file from the two words `Bus::Read64()` gives. The last word of the bus is
 *        the first of the register file.
 * @param bytes Where the eight bytes go.
 * @param words The bus's two words.
 * @param big Whether the data is big-endian (EPSR.BE).
 */
static inline void put_register_words(std::uint8_t *bytes, const std::array<std::uint32_t, 2> &words, bool big) {
  put_bus_word(bytes, std::get<1>(words), big);
  put_bus_word(bytes + 4, std::get<0>(words), big);
}

/**
 * @brief Writes sixteen bytes of the register file from the four words `Bus::Read128()` gives. The bus orders the words
 *        of each 64-bit half by the byte order, and the halves by their address in both, so the half at the address
 *        belongs to the lower register pair either way.
 * @param bytes Where the sixteen bytes go.
 * @param words The bus's four words.
 * @param big Whether the data is big-endian (EPSR.BE).
 */
static inline void put_register_words(std::uint8_t *bytes, const std::array<std::uint32_t, 4> &words, bool big) {
  put_bus_word(bytes, std::get<3>(words), big);
  put_bus_word(bytes + 4, std::get<2>(words), big);
  put_bus_word(bytes + 8, std::get<1>(words), big);
  put_bus_word(bytes + 12, std::get<0>(words), big);
}

/**
 * @brief Gives the two words `Bus::Write64()` takes for eight bytes of the register file, the reverse of
 *        `put_register_words()`.
 * @param bytes The eight bytes.
 * @param big Whether the data is big-endian (EPSR.BE).
 * @return The bus's two words.
 */
static inline std::array<std::uint32_t, 2> get_register_words64(const std::uint8_t *bytes, bool big) { return {get_bus_word(bytes + 4, big), get_bus_word(bytes, big)}; }

/**
 * @brief Gives the four words `Bus::Write128()` takes for sixteen bytes of the register file, the reverse of
 *        `put_register_words()`.
 * @param bytes The sixteen bytes.
 * @param big Whether the data is big-endian (EPSR.BE).
 * @return The bus's four words.
 */
static inline std::array<std::uint32_t, 4> get_register_words128(const std::uint8_t *bytes, bool big) {
  return {get_bus_word(bytes + 12, big), get_bus_word(bytes + 8, big), get_bus_word(bytes + 4, big), get_bus_word(bytes, big)};
}

/// The bytes of the aligned 64-bit word a little-endian access of 1, 2 or 4 bytes stays in: `8`.
constexpr std::uint32_t kLittleEndianSpan = 8;

/// The bits by which the host's little-endian word of video memory is the bus's word rotated right: `8`, one byte
/// (`Bus::VideoPage()`).
constexpr int kVideoWordRotation = 8;

/**
 * @brief Gives the address at which a little-endian access reaches its bytes in the bus's calls: the address with its
 *        low three bits flipped for a byte, its bits 1 and 2 for a 16-bit word and its bit 2 for a 32-bit word.
 * @param address The access's address.
 * @param size The access's bytes: 1, 2 or 4.
 * @return The address in the bus's calls.
 */
static inline std::uint32_t little_endian_address(std::uint32_t address, int size) { return address ^ (kLittleEndianSpan - static_cast<std::uint32_t>(size)); }

/**
 * @brief Gives the address of the first byte an access reaches, as a big-endian access of one byte reaches it.
 * @param address The access's address.
 * @param size The access's bytes: 1, 2, 4, 8 or 16.
 * @param big Whether the data is big-endian (EPSR.BE).
 * @return The address itself where the data is big-endian or the access has 8 or 16 bytes, and
 *         `little_endian_address()` otherwise.
 */
static inline std::uint32_t first_byte_address(std::uint32_t address, int size, bool big) {
  if (big || static_cast<std::uint32_t>(size) >= kLittleEndianSpan) {
    return address;
  }
  return little_endian_address(address, size);
}

/**
 * @brief Gives the offset in a page's host memory of the byte a big-endian access of one byte reaches. RAM keeps every
 *        byte at its own offset; video memory keeps the bytes at a word's offsets 0 and 2 swapped.
 * @tparam Layout How the page's bytes lie.
 * @param offset The access's offset in the page.
 * @return The offset in the page's host memory.
 */
template <PageLayout Layout>
static inline std::uint32_t host_offset(std::uint32_t offset) {
  if constexpr (Layout == PageLayout::Video) {
    return offset ^ ((~offset & 1U) << 1U);
  } else {
    return offset;
  }
}

/**
 * @brief Gives the word a big-endian `Bus::Read32()` gives at an aligned offset. RAM keeps its bytes most significant
 *        first; the host's little-endian word of video memory is the word rotated right by `kVideoWordRotation`.
 * @tparam Layout How the page's bytes lie.
 * @param page The page's host memory.
 * @param offset The word's offset in the page, a multiple of 4.
 * @return The word.
 */
template <PageLayout Layout>
static inline std::uint32_t get_page_word(const std::uint8_t *page, std::uint32_t offset) {
  if constexpr (Layout == PageLayout::Video) {
    return std::rotl(get_word_lsb_first(page + offset), kVideoWordRotation);
  } else {
    return get_word_msb_first(page + offset);
  }
}

/**
 * @brief Stores the word a big-endian `Bus::Write32()` stores at an aligned offset, the reverse of `get_page_word()`.
 * @tparam Layout How the page's bytes lie.
 * @param page The page's host memory.
 * @param offset The word's offset in the page, a multiple of 4.
 * @param word The word.
 */
template <PageLayout Layout>
static inline void put_page_word(std::uint8_t *page, std::uint32_t offset, std::uint32_t word) {
  if constexpr (Layout == PageLayout::Video) {
    put_word_lsb_first(page + offset, std::rotr(word, kVideoWordRotation));
  } else {
    put_word_msb_first(page + offset, word);
  }
}

/**
 * @brief Reads in place what `Bus::Read8()`, `Bus::Read16()` or `Bus::Read32()` gives.
 * @tparam Layout How the page's bytes lie.
 * @param page The page's host memory.
 * @param offset The access's offset in the page, a multiple of its size.
 * @param size The access's bytes: 1, 2 or 4.
 * @param big Whether the data is big-endian (EPSR.BE).
 * @return The value read.
 */
template <PageLayout Layout>
static inline std::uint32_t in_place_read(const std::uint8_t *page, std::uint32_t offset, int size, bool big) {
  const std::uint32_t at = big ? offset : little_endian_address(offset, size);
  if (size == 1) {
    return page[host_offset<Layout>(at)];
  }
  if (size == 2) {
    return (static_cast<std::uint32_t>(page[host_offset<Layout>(at)]) << 8U) | static_cast<std::uint32_t>(page[host_offset<Layout>(at + 1)]);
  }
  return get_page_word<Layout>(page, at);
}

/**
 * @brief Writes in place what `Bus::Write8()`, `Bus::Write16()` or `Bus::Write32()` stores.
 * @tparam Layout How the page's bytes lie.
 * @param page The page's host memory.
 * @param offset The access's offset in the page, a multiple of its size.
 * @param size The access's bytes: 1, 2 or 4.
 * @param data The value, in its low `size` bytes.
 * @param big Whether the data is big-endian (EPSR.BE).
 */
template <PageLayout Layout>
static inline void in_place_write(std::uint8_t *page, std::uint32_t offset, int size, std::uint32_t data, bool big) {  // NOLINT(bugprone-easily-swappable-parameters): the order is the bus's calls'
  const std::uint32_t at = big ? offset : little_endian_address(offset, size);
  if (size == 1) {
    page[host_offset<Layout>(at)] = static_cast<std::uint8_t>(data);
  } else if (size == 2) {
    page[host_offset<Layout>(at)] = static_cast<std::uint8_t>(data >> 8U);
    page[host_offset<Layout>(at + 1)] = static_cast<std::uint8_t>(data);
  } else {
    put_page_word<Layout>(page, at, data);
  }
}

/**
 * @brief Reads in place what `Bus::Read64()` gives.
 * @tparam Layout How the page's bytes lie.
 * @param page The page's host memory.
 * @param offset The access's offset in the page, a multiple of 8.
 * @param big Whether the data is big-endian (EPSR.BE).
 * @return The two words.
 */
template <PageLayout Layout>
static inline std::array<std::uint32_t, 2> in_place_read64(const std::uint8_t *page, std::uint32_t offset, bool big) {
  const std::uint32_t first = get_page_word<Layout>(page, offset);
  const std::uint32_t second = get_page_word<Layout>(page, offset + 4);
  if (big) {
    return {second, first};
  }
  return {first, second};
}

/**
 * @brief Writes in place what `Bus::Write64()` stores.
 * @tparam Layout How the page's bytes lie.
 * @param page The page's host memory.
 * @param offset The access's offset in the page, a multiple of 8.
 * @param words The two words.
 * @param big Whether the data is big-endian (EPSR.BE).
 */
template <PageLayout Layout>
static inline void in_place_write64(std::uint8_t *page, std::uint32_t offset, const std::array<std::uint32_t, 2> &words, bool big) {
  put_page_word<Layout>(page, offset, big ? std::get<1>(words) : std::get<0>(words));
  put_page_word<Layout>(page, offset + 4, big ? std::get<0>(words) : std::get<1>(words));
}

/**
 * @brief Reads in place what `Bus::Read128()` gives: two halves in `in_place_read64()`'s order, the one at the address
 *        first.
 * @tparam Layout How the page's bytes lie.
 * @param page The page's host memory.
 * @param offset The access's offset in the page, a multiple of 16.
 * @param big Whether the data is big-endian (EPSR.BE).
 * @return The four words.
 */
template <PageLayout Layout>
static inline std::array<std::uint32_t, 4> in_place_read128(const std::uint8_t *page, std::uint32_t offset, bool big) {
  const auto low = in_place_read64<Layout>(page, offset, big);
  const auto high = in_place_read64<Layout>(page, offset + 8, big);
  return {std::get<0>(low), std::get<1>(low), std::get<0>(high), std::get<1>(high)};
}

/**
 * @brief Writes in place what `Bus::Write128()` stores.
 * @tparam Layout How the page's bytes lie.
 * @param page The page's host memory.
 * @param offset The access's offset in the page, a multiple of 16.
 * @param words The four words.
 * @param big Whether the data is big-endian (EPSR.BE).
 */
template <PageLayout Layout>
static inline void in_place_write128(std::uint8_t *page, std::uint32_t offset, const std::array<std::uint32_t, 4> &words, bool big) {
  in_place_write64<Layout>(page, offset, {std::get<0>(words), std::get<1>(words)}, big);
  in_place_write64<Layout>(page, offset + 8, {std::get<2>(words), std::get<3>(words)}, big);
}

/**
 * @brief Makes a floating-point load in place. A word of the bus goes into the register file whole: as it is where the
 *        data is big-endian, and with its bytes reversed where it is little-endian. The last word of the bus is the
 *        first of the register file.
 * @tparam Layout How the page's bytes lie.
 * @param page The page's host memory.
 * @param offset The access's offset in the page, a multiple of its size.
 * @param size The load's bytes: 4, 8 or 16.
 * @param dest Where the register file's bytes go.
 * @param big Whether the data is big-endian (EPSR.BE).
 */
template <PageLayout Layout>
static inline void fp_read_in_place(const std::uint8_t *page, std::uint32_t offset, int size, std::uint8_t *dest, bool big) {  // NOLINT(bugprone-easily-swappable-parameters): the order is the bus's calls'
  if (size == 4) {
    put_word_msb_first(dest, in_place_read<Layout>(page, offset, 4, big));
  } else if (size == 8) {
    put_register_words(dest, in_place_read64<Layout>(page, offset, big), big);
  } else {
    put_register_words(dest, in_place_read128<Layout>(page, offset, big), big);
  }
}

/**
 * @brief Makes a floating-point store in place, the reverse of `fp_read_in_place()`. `pst.d` writes the bytes its
 *        pixel mask chooses, the byte of the highest address from the first of the register file.
 * @tparam Layout How the page's bytes lie.
 * @param page The page's host memory.
 * @param offset The access's offset in the page, a multiple of its size.
 * @param size The store's bytes: 4, 8 or 16.
 * @param data The register file's bytes.
 * @param wmask The pixel mask of `pst.d`, a bit for each of the eight bytes; `0xff` for every other store.
 * @param big Whether the data is big-endian (EPSR.BE).
 */
template <PageLayout Layout>
static inline void fp_write_in_place(std::uint8_t *page, std::uint32_t offset, int size, const std::uint8_t *data, std::uint32_t wmask, bool big) {  // NOLINT(bugprone-easily-swappable-parameters): the order is the bus's calls'
  if (size == 4) {
    in_place_write<Layout>(page, offset, 4, get_word_msb_first(data), big);
  } else if (size == 8 && wmask == 0xff) {
    in_place_write64<Layout>(page, offset, get_register_words64(data, big), big);
  } else if (size == 16) {
    in_place_write128<Layout>(page, offset, get_register_words128(data, big), big);
  } else {
    for (std::uint32_t byte = 0; byte < 8; ++byte) {
      if ((wmask & (0x80U >> byte)) != 0) {
        in_place_write<Layout>(page, offset + 7 - byte, 1, data[byte], big);
      }
    }
  }
}

}  // namespace prvsly::dimension
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,cppcoreguidelines-pro-bounds-pointer-arithmetic)
