/**
 * @file list_entry.cpp
 * @brief The BCM2712's display list entries: see `list_entry.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/display/pi5/list_entry.hpp"

#include "boards/raspberry-pi/display/pi5/regs.hpp"
#include "core/numbers/rounding.hpp"

#include <algorithm>
#include <array>

namespace kms {

namespace {

/// The largest size: `8192`. Sizes are written less one, so the largest is
/// the field's largest plus one.
constexpr unsigned kSizeMax = FieldMax(hvs::SizeW) + 1;
/// Pointer 1 holds the address's low 32 bits; pointer 0 the rest, from bit
/// `32` on.
constexpr unsigned kAddressHighShift = 32;
/// The bits an address may have: `40`; a plane above them isn't shown.
constexpr unsigned kAddressBits = kAddressHighShift + (hvs::Ptr0Address.high - hvs::Ptr0Address.low + 1);

// Prefetch memory per line, as Linux's vc6_upm_size() works it out: the
// pitch plus 62 bytes, in 32-byte words.
constexpr unsigned kUpmLineSlackBytes = 62;  ///< Added to the pitch: `62` bytes.
constexpr unsigned kUpmWordBytes = 32;       ///< The words it is counted in: `32` bytes, rounded down.

// Line buffer memory, as Linux's vc4_lbm_channel_size(): the narrower of
// source and screen, to 4 pixels, 4 words a component with the vertical
// PPF, 3 components for RGB without alpha, 128 words a block.
constexpr unsigned kLbmWidthGranule = 4;       ///< Pixels are counted in fours: `4`.
constexpr unsigned kLbmWordsPerComponent = 4;  ///< Words a pixel's component: `4`.
constexpr unsigned kLbmRgbComponents = 3;      ///< Components of RGB: `3`.
constexpr unsigned kLbmWordsPerBlock = 128;    ///< Words a block: `128`.
/// An entry of the firmware's may take 4 components: `4`, so its blocks are
/// counted 4/3 of an RGB plane's.
constexpr unsigned kLbmMostComponents = 4;
/// One block more covers the rounding: `1`.
constexpr unsigned kLbmSpareBlocks = 1;

// Where the words are in an RGB entry: control 0, then position 0, control
// 2, position 1 (scaled only), position 2, the context word, pointer 0 to
// 2, and with vertical scaling the line buffer's start.
constexpr std::size_t kScreenSizeWord = 3;         ///< Position 1, when scaled: word `3`.
constexpr std::size_t kSourceSizeWordScaled = 4;   ///< Position 2, when scaled: word `4`.
constexpr std::size_t kPointer0Unity = 5;          ///< Pointer 0, unscaled: word `5`.
constexpr std::size_t kPointer0Scaled = 6;         ///< Pointer 0, scaled: word `6`.
constexpr std::size_t kPointer1AfterPointer0 = 1;  ///< Pointer 1, `1` word after pointer 0.
constexpr std::size_t kPitchAfterPointer0 = 2;     ///< Pointer 2, `2` words after pointer 0.
constexpr std::size_t kLbmAfterPointer0 = 3;       ///< The line buffer's start, `3` words after pointer 0.
/// The shortest RGB entry: `9` words; a shorter one isn't read.
constexpr unsigned kEntryWordsMin = 9;
/// Pointer 0's buffer lines: `0`, which stands for 2.
constexpr std::uint32_t kUpmLinesTwo = 0;

/**
 * @brief The line buffer blocks an RGB plane needs.
 * @param src_width The source's pixels a line.
 * @param width Its pixels a line on the screen.
 * @return The blocks, rounded up.
 */
unsigned LbmBlocks(unsigned src_width, unsigned width) {
  const unsigned pixels = prvsly::RoundUpToMultiple(std::min(src_width, width), kLbmWidthGranule);
  return prvsly::DivideRoundingUp(pixels * kLbmWordsPerComponent * kLbmRgbComponents, kLbmWordsPerBlock);
}

/**
 * @brief Whether the entry's fields can hold a plane and its memory.
 * @param plane The plane.
 * @param memory Where its share of the HVS's memories is.
 * @return `false` for a plane with a side of `0`, or one too big, too far
 *         out or too high in memory, as `BuildList()` lists; `true`
 *         otherwise.
 */
bool Fits(const Plane &plane, const PlaneMemory &memory) {
  return plane.src_width != 0 && plane.src_height != 0 && plane.width != 0 && plane.height != 0 &&
         plane.src_width <= kSizeMax && plane.src_height <= kSizeMax && plane.width <= kSizeMax &&
         plane.height <= kSizeMax && plane.left <= FieldMax(hvs::Pos0X) &&
         plane.top <= FieldMax(hvs::Pos0Y) && plane.pitch <= FieldMax(hvs::Pitch) &&
         memory.upm_handle < hvs::UpmHandles && memory.upm_base <= FieldMax(hvs::Ptr0UpmBase) &&
         (plane.address >> kAddressBits) == 0;
}

}  // namespace

unsigned UpmUnitsFor(unsigned pitch) {
  const unsigned line = (pitch + kUpmLineSlackBytes) / kUpmWordBytes * kUpmWordBytes;
  return prvsly::DivideRoundingUp(line * hvs::UpmLines, hvs::UpmUnitBytes);
}

unsigned LbmBlocksFor(const Plane &plane) {
  if (ScalingFor(plane.src_height, plane.height) != Scaling::Ppf) {
    return 0;
  }
  return LbmBlocks(plane.src_width, plane.width);
}

std::optional<DisplayList> BuildList(const Plane &plane, const PlaneMemory &memory, bool stepping_d) {
  if (!Fits(plane, memory)) {
    return std::nullopt;
  }
  const std::optional<PlaneScaling> scaling = ScalingOf(plane);
  if (!scaling) {
    return std::nullopt;
  }
  DisplayList list;
  list.Add(scaling->Control0() | (stepping_d ? Put(hvs::CtlAlphaMask, hvs::AlphaMaskFixed) : 0));
  list.Add(Put(hvs::Pos0X, plane.left) | Put(hvs::Pos0Y, plane.top));
  list.Add(stepping_d ? hvs::Ctl2FixedD : hvs::Ctl2FixedC);
  if (!scaling->Unity()) {
    list.Add(Put(hvs::SizeW, plane.width - 1) | Put(hvs::SizeH, plane.height - 1));
  }
  list.Add(Put(hvs::SizeW, plane.src_width - 1) | Put(hvs::SizeH, plane.src_height - 1));
  list.Add(hvs::Context);
  list.Add(Put(hvs::Ptr0UpmBase, memory.upm_base) | Put(hvs::Ptr0UpmHandle, memory.upm_handle) |
           Put(hvs::Ptr0UpmLines, kUpmLinesTwo) |
           Put(hvs::Ptr0Address, static_cast<std::uint32_t>(plane.address >> kAddressHighShift)));
  list.Add(static_cast<std::uint32_t>(plane.address));
  list.Add(Put(hvs::Pitch, plane.pitch));
  AddScalingWords(list, plane, *scaling, memory.scaling, PpfStep::Even);
  // Each entry ends with an end word, counted in its size; another ends
  // the list.
  list.Add(hvs::CtlEnd);
  list.words.at(kControl0Word) |= Put(hvs::CtlSize, static_cast<std::uint32_t>(list.count));
  list.Add(hvs::CtlEnd);
  return list;
}

std::optional<EntryUse> ReadEntry(std::span<const std::uint32_t> words) {
  // The firmware's entries are read as RGB planes are laid out.
  std::array<std::uint32_t, kMaxEntryWords> entry{};
  const std::size_t available = std::min(words.size(), entry.size());
  std::copy_n(words.begin(), available, entry.begin());
  const std::uint32_t control = entry.at(kControl0Word);
  if (available == 0 || (control & hvs::CtlEnd) != 0) {
    return std::nullopt;
  }
  const unsigned size = Get(hvs::CtlSize, control);
  if (size < kEntryWordsMin || size > available) {
    return std::nullopt;
  }
  const bool unity = (control & hvs::CtlUnity) != 0;
  const std::size_t pointer0 = unity ? kPointer0Unity : kPointer0Scaled;
  EntryUse use;
  use.words = size;
  use.has_upm = true;
  use.upm_handle = Get(hvs::Ptr0UpmHandle, entry.at(pointer0));
  use.upm_base = Get(hvs::Ptr0UpmBase, entry.at(pointer0));
  use.pitch = Get(hvs::Pitch, entry.at(pointer0 + kPitchAfterPointer0));
  use.upm_units = UpmUnitsFor(use.pitch);
  use.address = std::uint64_t{Get(hvs::Ptr0Address, entry.at(pointer0))} << kAddressHighShift |
                entry.at(pointer0 + kPointer1AfterPointer0);
  const std::uint32_t mode = Get(hvs::CtlScl0, control);
  if (!unity && (mode == hvs::SclPpfBoth || mode == hvs::SclPpfVertical) &&
      pointer0 + kLbmAfterPointer0 < size) {
    const unsigned src_width = Get(hvs::SizeW, entry.at(kSourceSizeWordScaled)) + 1;
    const unsigned width = Get(hvs::SizeW, entry.at(kScreenSizeWord)) + 1;
    use.has_lbm = true;
    use.lbm = entry.at(pointer0 + kLbmAfterPointer0);
    use.lbm_blocks = LbmBlocks(src_width, width) * kLbmMostComponents / kLbmRgbComponents + kLbmSpareBlocks;
  }
  return use;
}

}  // namespace kms
