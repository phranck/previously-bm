/**
 * @file framebuffer_screen.cpp
 * @brief The picture in the firmware's framebuffer: see
 *        `framebuffer_screen.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/picture/framebuffer_screen.hpp"

#include "boards/raspberry-pi/circle/pi_cores.hpp"
#include "boards/raspberry-pi/picture/device_memory.hpp"
#include "boards/raspberry-pi/picture/log_source.hpp"
#include "core/picture/rgb565.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "core/memory/span_at.hpp"

#include <algorithm>
#include <array>
#include <new>
#include <circle/bcmpropertytags.h>
#include <circle/multicore.h>
#include <circle/sched/scheduler.h>
#include <circle/timer.h>

namespace av {

namespace {

/// The display's size if the firmware doesn't say, or says something not
/// believed: 640x480. The framebuffer is then that size.
constexpr kms::Size kDisplayDefault = {.width = 640, .height = 480};
/// The smallest size believed: 640x480, `kDisplayDefault`.
constexpr kms::Size kDisplayMin = kDisplayDefault;
/// The largest size believed: 4096x2160, as `CBcmFrameBuffer` limits it.
constexpr kms::Size kDisplayMax = {.width = 4096, .height = 2160};

/// The depths asked for, in turn: RGB565, `16`, what the emulator draws, so
/// lines are copied as they are; `32` if the firmware refuses it.
constexpr std::array<unsigned, 2> kSharpDepths = {FramebufferScreen::kRgb565Depth, FramebufferScreen::kArgbDepth};
/// Two pages, flipped with the virtual offset: `TRUE`, as asked of the
/// firmware, which may still give one.
constexpr boolean kDoubleBuffered = TRUE;
constexpr unsigned kBitsPerByte = 8;             ///< A byte's bits: `8`.
/// A double buffered framebuffer's pages: `2`. `Take()` counts two only if
/// the buffer has room for both.
constexpr unsigned kTwoPages = 2;

/// Two 32-bit pixels of opaque black, `rgb565::kOpaque` in each half of a
/// 64-bit word, which `Clear()` fills a 32-bit framebuffer with. 16-bit black
/// is `0`.
constexpr std::uint64_t kOpaqueBlackPair =
    std::uint64_t{rgb565::kOpaque} << (sizeof(std::uint32_t) * kBitsPerByte) | rgb565::kOpaque;

/// The wait for vsync starts this long before the vertical blank is due: 3
/// ms, `3000` ticks of Circle's clock. Until then Circle's tasks run, so a
/// larger margin leaves them less of each frame. A frame not longer than it
/// is waited for in the mailbox call whole.
constexpr std::uint64_t kVsyncMarginTicks = 3ULL * (CLOCKHZ / 1000);

/**
 * @brief Whether a size is one the firmware means.
 * @param size The size.
 * @return `true` within `kDisplayMin` to `kDisplayMax`, both sides; `false`
 *         otherwise.
 */
bool Believable(const kms::Size &size) {
  return size.width >= kDisplayMin.width && size.width <= kDisplayMax.width && size.height >= kDisplayMin.height &&
         size.height <= kDisplayMax.height;
}

}  // namespace

kms::Size QueryDisplaySize() {
  CBcmPropertyTags tags;
  TPropertyTagDisplayDimensions dimensions{};
  if (tags.GetTag(PROPTAG_GET_DISPLAY_DIMENSIONS, &dimensions, sizeof dimensions)) {
    const kms::Size size = {.width = dimensions.nWidth, .height = dimensions.nHeight};
    if (Believable(size)) {
      return size;
    }
  }
  return kDisplayDefault;
}

bool FramebufferScreen::Take(const kms::Size &size, std::span<const unsigned> depths) {
  for (const unsigned depth : depths) {
    std::unique_ptr<CBcmFrameBuffer> framebuffer{
        new (std::nothrow) CBcmFrameBuffer(size.width, size.height, depth, 0, 0, 0, kDoubleBuffered)};
    if (framebuffer == nullptr) {
      return false;
    }
    if (!framebuffer->Initialize()) {
      continue;
    }
    // The depth and size the firmware actually gave, from the pitch and the
    // buffer's size: the Pi 5's firmware keeps the depth set in config.txt,
    // and may leave out the second page.
    const unsigned width = framebuffer->GetWidth();
    const unsigned height = framebuffer->GetHeight();
    const unsigned pitch = framebuffer->GetPitch();
    const unsigned bytes = width != 0 ? pitch / width : 0;
    if ((bytes == 1 || bytes == kRgb565Depth / kBitsPerByte || bytes == kArgbDepth / kBitsPerByte) && height != 0) {
      m_nDepth = bytes * kBitsPerByte;
      m_nPages = framebuffer->GetSize() >= std::uint64_t{kTwoPages} * height * pitch ? kTwoPages : 1;
      m_FrameBuffer = std::move(framebuffer);
      return true;
    }
  }
  return false;
}

bool FramebufferScreen::Initialize(const kms::Size &display) {
  if (!Take(display, kSharpDepths)) {
    prvsly::LogLine(kLogSource, LogError) << "Cannot allocate a framebuffer";
    return false;
  }
  m_Size = {.width = m_FrameBuffer->GetWidth(), .height = m_FrameBuffer->GetHeight()};
  m_nPitch = m_FrameBuffer->GetPitch();
  prvsly::LogLine(kLogSource, LogNotice)
      << "Framebuffer " << m_Size.width << 'x' << m_Size.height << ", " << m_nDepth << " bit, " << m_nPages
      << " page(s) (display " << display.width << 'x' << display.height << "), pitch " << m_nPitch << ", "
      << m_FrameBuffer->GetSize() << " bytes at " << prvsly::Hex{.value = m_FrameBuffer->GetBuffer(), .digits = 1};
  Clear();
  m_FrameBuffer->SetVirtualOffset(0, 0);
  m_nBackPage = 1;
  return true;
}

std::span<std::uint32_t> FramebufferScreen::Memory() const {
  const std::size_t bytes = std::size_t{m_nPages} * m_Size.height * m_nPitch;
  // The firmware gives the framebuffer as an address.
  auto *words = reinterpret_cast<std::uint32_t *>(m_FrameBuffer->GetBuffer());  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast,performance-no-int-to-ptr): see above
  return {words, bytes / sizeof(std::uint32_t)};
}

std::span<std::byte> FramebufferScreen::Page(unsigned page) const {
  const std::size_t page_bytes = std::size_t{m_Size.height} * m_nPitch;
  return std::as_writable_bytes(Memory()).subspan((page % m_nPages) * page_bytes, page_bytes);
}

std::span<std::byte> FramebufferScreen::BackLine(unsigned line) const {
  const std::size_t left = std::size_t{m_Placement.left} * (m_nDepth / kBitsPerByte);
  return Page(m_nBackPage).subspan(std::size_t{line} * m_nPitch + left, m_nPitch - left);
}

void FramebufferScreen::Clear() {
  const std::uint64_t black = m_nDepth == kArgbDepth ? kOpaqueBlackPair : 0;
  for (unsigned page = 0; page < m_nPages; page++) {
    FillDevice(Page(page), black);
  }
}

Placement FramebufferScreen::Place(const ViewRequest &request, const ViewRect &view) {
  m_Placement = PlaceView(m_Size, request, FramebufferAlignment(m_nDepth));
  if (!m_SharpLine16.Allocate(m_Placement.width) || !m_SharpLine32.Allocate(m_Placement.width) || !m_Columns.Allocate(m_Placement.width)) {
    m_Placement = {};
  } else {
    const std::span<std::uint16_t> columns = m_Columns.Span();
    for (unsigned column = 0; column < m_Placement.width; column++) {
      prvsly::At(columns, column) = static_cast<std::uint16_t>(column * view.width / m_Placement.width);
    }
  }
  Clear();
  return m_Placement;
}

void FramebufferScreen::DrawSharp(const SourcePicture &source) {
  if (m_Columns.Empty() || m_SharpLine16.Empty() || m_SharpLine32.Empty() ||
      (m_nDepth != kRgb565Depth && m_nDepth != kArgbDepth)) {
    return;
  }
  const std::span<const std::uint16_t> columns = m_Columns.Span();
  const std::span<std::uint16_t> line16 = m_SharpLine16.Span();
  const std::span<std::uint32_t> line32 = m_SharpLine32.Span();
  const std::span<std::byte> drawn =
      m_nDepth == kRgb565Depth ? std::as_writable_bytes(line16) : std::as_writable_bytes(line32);
  if (m_Placement.height == 0) {
    return;
  }
  // The view's line last put into drawn: none yet.
  unsigned converted = source.view.height;
  for (unsigned row = 0; row < m_Placement.height; row++) {
    const auto line = static_cast<unsigned>(std::uint64_t{row} * source.view.height / m_Placement.height);
    if (line != converted) {
      const std::span<const std::uint16_t> pixels = source.ViewLine(line);
      if (m_nDepth == kRgb565Depth) {
        std::ranges::transform(columns, line16.begin(),
                               [&pixels](std::uint16_t column) { return prvsly::At(pixels, column); });
      } else {
        // 32-bit: the firmware's fall back, and the Pi 5's (it gives the
        // depth set in config.txt).
        std::ranges::transform(columns, line32.begin(), [&pixels](std::uint16_t column) {
          return Rgb565ToArgb(prvsly::At(pixels, column));
        });
      }
      converted = line;
    }
    CopyToDevice(BackLine(m_Placement.top + row), drawn, 0);
  }
}

void FramebufferScreen::Flip(bool wait_vsync) {
  // With one page the frame is drawn where it is shown.
  if (m_nPages == kTwoPages) {
    m_FrameBuffer->SetVirtualOffset(0, m_nBackPage * m_Size.height);
  }
  if (wait_vsync) {
    WaitForVerticalSync();
  }
  m_nBackPage ^= 1U;
}

void FramebufferScreen::WaitForVerticalSync() {
  // Circle's tasks (the network, Wi-Fi, the web UI) only run when core 1
  // yields. The firmware's wait for vsync is a mailbox call that holds core
  // 1, which leaves them one turn a frame, far too little for the Wi-Fi
  // driver. So they run until shortly before the vertical blank is due, and
  // only the rest of the frame is spent in the mailbox call. The period is
  // the shortest seen between two waits: a missed blank only makes one
  // longer, and the firmware's mode doesn't change while running.
  if (m_nVsyncPeriod > kVsyncMarginTicks) {
    const std::uint64_t due = m_nLastVsync + m_nVsyncPeriod - kVsyncMarginTicks;
    while (CTimer::GetClockTicks64() < due) {
      if (CMultiCoreSupport::ThisCore() == prvsly::kEmulatorCore) {
        CScheduler::Get()->Yield();
      }
    }
  }
  m_FrameBuffer->WaitForVerticalSync();
  const std::uint64_t now = CTimer::GetClockTicks64();
  if (m_nLastVsync != 0) {
    const std::uint64_t period = now - m_nLastVsync;
    if (m_nVsyncPeriod == 0 || period < m_nVsyncPeriod) {
      m_nVsyncPeriod = period;
    }
  }
  m_nLastVsync = now;
}

}  // namespace av
