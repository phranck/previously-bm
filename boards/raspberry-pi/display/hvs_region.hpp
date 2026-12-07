/**
 * @file hvs_region.hpp
 * @brief The kernel's part of the HVS's display list memory, laid out
 *        alike on both boards.
 *
 * The two filter kernels, two spare words, then two list slots of 32 words
 * each, used in turn, so the list being shown is never written to. It
 * starts at one of three bases, whichever is clear of the lists on every
 * enabled channel and of the other HDMI output's region (`FindBase()`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_HVS_REGION_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_HVS_REGION_HPP_

#include "boards/raspberry-pi/display/hvs_fields.hpp"
#include "boards/raspberry-pi/display/memory_areas.hpp"
#include "boards/raspberry-pi/display/scaler_kernels.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace kms {

/** @brief The kernel's part of display list memory. */
class ListRegion {
public:
  static constexpr unsigned kKernels = 2;      ///< The smooth and the sharp kernel: `2`.
  static constexpr unsigned kSpareWords = 2;   ///< Between the kernels and the slots: `2` words.
  /// List slots, used in turn: `2`, so the list being shown is never the one
  /// written.
  static constexpr unsigned kSlots = 2;
  /// One slot's words: `32`, more than a list's `kMaxListWords`, `24`.
  static constexpr unsigned kSlotWords = 32;
  /// The first slot's word, from the region's base: `24`, after the two
  /// kernels' `11` words each and the spare words.
  static constexpr unsigned kFirstSlot = kKernels * hvs::KernelWords + kSpareWords;
  /// The region's words: `88`. Each board's `Hvs` places the region where
  /// these words are clear of the firmware's lists.
  static constexpr unsigned kWords = kFirstSlot + kSlots * kSlotWords;
  /// Where the region may start, tried in turn: word `3072`, then `2048`,
  /// then `1024` of display list memory's `4096`. Without one clear of the
  /// firmware's lists the HVS isn't taken over.
  static constexpr std::array<unsigned, 3> kBases = {3072, 2048, 1024};

  ListRegion() = default;

  /**
   * @brief The region at a base.
   * @param base Its first word in display list memory, one of `kBases`.
   */
  explicit ListRegion(unsigned base) : m_nBase(base) {}

  /**
   * @brief Where a region goes: the first of `kBases` clear of the lists
   *        noted and of the other HDMI output's region.
   *
   * Both boards' `Hvs` place their region so, and with a picture on each
   * output, the two regions never overlap.
   *
   * @param lists The display list words the lists on every enabled channel
   *        use.
   * @param taken The other output's region while it has one
   *        (`PairedHvs::PairedRegion()`); of size `0` while there is none.
   * @return The base; `std::nullopt` if none is clear, and the channel then
   *         isn't taken over.
   */
  [[nodiscard]] static std::optional<unsigned> FindBase(const MemoryAreas &lists, const Area &taken) {
    return lists.FirstClear(kBases, kWords, std::span(&taken, 1));
  }

  /**
   * @brief The display list words the region takes.
   * @return From its base, `kWords` of them.
   */
  [[nodiscard]] Area Words() const { return {.base = m_nBase, .size = kWords}; }

  /**
   * @brief Where the smooth kernel is.
   * @return Its first word in display list memory: the base.
   */
  [[nodiscard]] unsigned SmoothKernel() const { return m_nBase; }

  /**
   * @brief Where the sharp kernel is.
   * @return Its first word in display list memory: `11` words after the
   *         base.
   */
  [[nodiscard]] unsigned SharpKernel() const { return m_nBase + hvs::KernelWords; }

  /**
   * @brief Where a plane's kernel is.
   * @param nearest `true` for sharp, `false` for smooth.
   * @return The kernel's first word in display list memory.
   */
  [[nodiscard]] unsigned Kernel(bool nearest) const { return nearest ? SharpKernel() : SmoothKernel(); }

  /**
   * @brief Writes both kernels, as `HvsChannel::UseRegion()` takes the region
   *        over.
   * @param write Called as `write(index, word)` to put a word at an index of
   *        display list memory.
   */
  template <typename WriteWord>
  void UploadKernels(WriteWord write) const {
    const KernelPacked smooth = KernelWords(Filter::Smooth);
    const KernelPacked sharp = KernelWords(Filter::Sharp);
    for (unsigned index = 0; index < hvs::KernelWords; index++) {
      write(SmoothKernel() + index, smooth.at(index));
      write(SharpKernel() + index, sharp.at(index));
    }
  }

  /**
   * @brief Writes a list to the next slot, and makes the other slot the
   *        next.
   * @param words The list, up to `kSlotWords`.
   * @param write As for `UploadKernels()`.
   * @return The slot's first word, for the channel's list pointer.
   */
  template <typename WriteWord>
  unsigned WriteList(std::span<const std::uint32_t> words, WriteWord write) {
    const unsigned slot = m_nBase + kFirstSlot + m_nNextSlot * kSlotWords;
    unsigned index = slot;
    for (const std::uint32_t word : words) {
      write(index++, word);
    }
    m_nNextSlot = (m_nNextSlot + 1) % kSlots;
    return slot;
  }

private:
  unsigned m_nBase = 0;          ///< The region's first word; `0` by default.
  unsigned m_nNextSlot = 0;      ///< The slot written next, `0` or `1`; `0` at the start.
};

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_HVS_REGION_HPP_
