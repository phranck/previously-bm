/**
 * @file heap_array.hpp
 * @brief An array on the heap whose size is known only at run time.
 *
 * `std::nothrow` makes an allocation failure a null result rather than an
 * exception, so an allocation is checked, not assumed (SEI CERT MEM52-CPP).
 * The elements are left uninitialized, as most arrays here are written whole
 * before they are read; `Fill()` sets them where they aren't. The array is
 * handed out as a `std::span`, so every access is bounded.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_MEMORY_HEAP_ARRAY_HPP_
#define PRVSLY_CORE_MEMORY_HEAP_ARRAY_HPP_

#include <algorithm>
#include <cstddef>
#include <memory>
#include <new>
#include <span>

namespace prvsly {

/**
 * @brief An array on the heap, empty until allocated.
 *
 * The Pi's picture keeps the emulator's frame and its drawn lines in them
 * (`boards/raspberry-pi/picture/video_output.hpp`, `framebuffer_screen.hpp`),
 * and so do the desktop simulator's frame buffer
 * (`boards/desktop/picture/sim_picture.hpp`), the frame shadow
 * (`core/picture/frame_shadow.hpp`), the HDMI sound's DMA buffers
 * (`boards/raspberry-pi/sound/hdmi_sound_device.hpp`) and the emulator's
 * network, socket and screen buffers (`emulator/previous/`).
 *
 * @tparam T The elements' type, trivially constructible.
 */
template <typename T>
class HeapArray {
public:
  /**
   * @brief Replaces the array with one of a size; the old one is freed.
   * @param count The elements, any number; `0` leaves the array empty.
   * @return `true` once the array holds @p count elements, uninitialized;
   *         `false` if there isn't the memory, and the array is empty then.
   */
  bool Allocate(std::size_t count) {
    if (count == 0) {
      Reset();
      return true;
    }
    m_Items = std::unique_ptr<T[]>(new (std::nothrow) T[count]);  // NOLINT(cppcoreguidelines-avoid-c-arrays): the one owner of a heap array
    m_nCount = m_Items ? count : 0;
    return m_Items != nullptr;
  }

  /** @brief Frees the array, which is empty from then on. */
  void Reset() {
    m_Items.reset();
    m_nCount = 0;
  }

  /**
   * @brief Sets every element; nothing while the array is empty.
   * @param value The value, any.
   */
  void Fill(const T &value) { std::ranges::fill(Span(), value); }

  /**
   * @brief The elements.
   * @return Them; empty before `Allocate()`, after `Reset()`, or without the
   *         memory.
   */
  [[nodiscard]] std::span<T> Span() const { return {m_Items.get(), m_nCount}; }

  /**
   * @brief Whether there are no elements.
   * @return `true` before `Allocate()`, after `Reset()`, without the memory,
   *         or for `0` elements; `false` otherwise.
   */
  [[nodiscard]] bool Empty() const { return m_nCount == 0; }

private:
  // NOLINTNEXTLINE(cppcoreguidelines-avoid-c-arrays): the one owner of a heap array
  std::unique_ptr<T[]> m_Items;  ///< The elements; `nullptr` at the start.
  /// How many there are, from `0`; `0` at the start, and while `m_Items` is
  /// `nullptr`.
  std::size_t m_nCount = 0;
};

}  // namespace prvsly

#endif  // PRVSLY_CORE_MEMORY_HEAP_ARRAY_HPP_
