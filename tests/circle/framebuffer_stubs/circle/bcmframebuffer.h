/**
 * @file bcmframebuffer.h
 * @brief A configurable framebuffer double for allocation, drawing and timing tests.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_TESTS_CIRCLE_STUBS_BCMFRAMEBUFFER_H_
#define PRVSLY_TESTS_CIRCLE_STUBS_BCMFRAMEBUFFER_H_

#include <circle/types.h>

#include <cstddef>

class CBcmFrameBuffer;

namespace framebuffer_test {

/** @brief Firmware behavior used by subsequently created framebuffers. */
struct FramebufferBehavior {
  bool initialize = true;  ///< Whether initialization generally succeeds.
  bool depth16 = true;     ///< Whether 16-bit initialization succeeds.
  unsigned pages = 2;      ///< Reported pages when double buffering is requested.
};

/// Behavior of subsequently created framebuffers; reset by every host test.
inline FramebufferBehavior g_Behavior{};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): state of the host double
/// The most recently created framebuffer, owned by the production screen under test.
inline CBcmFrameBuffer *g_pLastCreated = nullptr;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): access to the double's observable state

}  // namespace framebuffer_test

/** @brief A framebuffer geometry double whose opaque address is never accessed. */
class CBcmFrameBuffer {
public:
  /**
   * @brief Creates a framebuffer with the requested geometry.
   * @param width The pixels per row.
   * @param height The rows.
   * @param depth The bits per pixel.
   * @param virtual_width Unused host-double parameter.
   * @param virtual_height Unused host-double parameter.
   * @param display Unused host-double parameter.
   * @param double_buffered Whether the reported size includes the configured pages.
   */
  CBcmFrameBuffer(unsigned width, unsigned height, unsigned depth, unsigned virtual_width = 0, unsigned virtual_height = 0,
                  unsigned display = 0, boolean double_buffered = FALSE)
      : m_nWidth(width), m_nHeight(height), m_nDepth(depth), m_nPitch(width * (depth / kBitsPerByte)),
        m_nBytes(m_nPitch * height * (double_buffered ? framebuffer_test::g_Behavior.pages : 1U)) {
    static_cast<void>(virtual_width);
    static_cast<void>(virtual_height);
    static_cast<void>(display);
    framebuffer_test::g_pLastCreated = this;
  }

  /**
   * @brief Applies the configured firmware outcome.
   * @return `TRUE` when initialization and the requested depth are available.
   */
  boolean Initialize() {
    const bool works = framebuffer_test::g_Behavior.initialize && (m_nDepth != kRgb565Depth || framebuffer_test::g_Behavior.depth16);
    return works ? TRUE : FALSE;
  }

  /** @brief The width. @return Pixels per row. */
  u32 GetWidth() const { return m_nWidth; }
  /** @brief The height. @return Rows. */
  u32 GetHeight() const { return m_nHeight; }
  /** @brief The pitch. @return Bytes per row. */
  u32 GetPitch() const { return m_nPitch; }
  /** @brief The depth. @return Bits per pixel. */
  u32 GetDepth() const { return m_nDepth; }
  /** @brief The opaque buffer address. @return An aligned value that only the device-memory double receives. */
  u32 GetBuffer() const { return kBufferAddress; }
  /** @brief The buffer's bytes. @return The byte count of all pages. */
  u32 GetSize() const { return static_cast<u32>(m_nBytes); }

  /**
   * @brief Records a vertical offset.
   * @param x Unused horizontal offset.
   * @param y The vertical offset to expose through `VirtualY()`.
   * @return Always `TRUE`.
   */
  boolean SetVirtualOffset(u32 x, u32 y) {
    static_cast<void>(x);
    m_nVirtualY = y;
    return TRUE;
  }

  /** @brief Counts a vertical sync. @return Always `TRUE`. */
  boolean WaitForVerticalSync() {
    ++m_nVerticalSyncs;
    return TRUE;
  }

  /** @brief The last vertical offset. @return Pixels passed to `SetVirtualOffset()`. */
  [[nodiscard]] u32 VirtualY() const { return m_nVirtualY; }
  /** @brief The number of vertical syncs. @return Calls of `WaitForVerticalSync()`. */
  [[nodiscard]] unsigned VerticalSyncs() const { return m_nVerticalSyncs; }

private:
  static constexpr u32 kBufferAddress = 0x10000000U;  ///< A fake 256 MiB address, aligned for the production layout code.
  static constexpr unsigned kBitsPerByte = 8;         ///< Bits in one byte.
  static constexpr unsigned kRgb565Depth = 16;        ///< RGB565 bits per pixel.

  unsigned m_nWidth = 0;          ///< Pixels per row.
  unsigned m_nHeight = 0;         ///< Rows.
  unsigned m_nDepth = 0;          ///< Bits per pixel.
  unsigned m_nPitch = 0;          ///< Bytes per row.
  std::size_t m_nBytes = 0;       ///< Bytes in all reported pages.
  u32 m_nVirtualY = 0;            ///< The last recorded vertical offset.
  unsigned m_nVerticalSyncs = 0;  ///< Recorded vertical syncs.
};

#endif  // PRVSLY_TESTS_CIRCLE_STUBS_BCMFRAMEBUFFER_H_
