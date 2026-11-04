/**
 * @file device_memory.hpp
 * @brief Writing the firmware's framebuffer, which is Device memory.
 *
 * Circle maps the memory above the ARM's, where the firmware puts the
 * framebuffer, as Device-nGnRE, where unaligned accesses fault. So the
 * framebuffer is written in aligned pairs of 8-byte stores (STP), as
 * Circle's own `memcpy()` and `memset()` write it: no unaligned or vector
 * stores, and no `DC ZVA`. Where a row isn't aligned, Circle's `memcpy()`,
 * which checks alignment itself, copies it. `FramebufferScreen` writes the
 * framebuffer through these two alone (`framebuffer_screen.cpp`).
 *
 * Sources: Circle, `lib/translationtable64.cpp` and `lib/memory64.cpp` (the
 * mapping); Arm Architecture Reference Manual (Armv8-A), the alignment
 * rule for Device memory.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_PICTURE_DEVICE_MEMORY_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_PICTURE_DEVICE_MEMORY_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

namespace av {

/**
 * @brief Copies a row to the framebuffer.
 *
 * In aligned pairs where @p destination starts on 8 bytes and @p source is
 * a whole number of 16-byte pairs, else with Circle's `memcpy()`.
 * `FramebufferScreen::DrawSharp()` copies each line of the picture this way.
 *
 * @param destination Where it goes, in the framebuffer, at least as long
 *        as @p source.
 * @param source The row, a whole number of 8-byte words; where it can't be
 *        stored in aligned pairs, @p or_mask is put into it first.
 * @param or_mask ORed into every 8 bytes on the way (the alpha bytes of
 *        32-bit pixels); `0` for none, which is what every caller passes.
 */
void CopyToDevice(std::span<std::byte> destination, std::span<std::byte> source, std::uint64_t or_mask);

/**
 * @brief Fills the framebuffer.
 *
 * `FramebufferScreen::Clear()` paints the pages black this way.
 *
 * @param destination The bytes filled.
 * @param word The 8-byte word repeated: `0` for 16-bit black, two pixels of
 *        opaque black for 32-bit. Where the bytes can't be stored in aligned
 *        pairs, as when @p destination isn't on 8 bytes or not a whole
 *        number of 16-byte pairs long, they are zeroed instead.
 */
void FillDevice(std::span<std::byte> destination, std::uint64_t word);

}  // namespace av

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_PICTURE_DEVICE_MEMORY_HPP_
