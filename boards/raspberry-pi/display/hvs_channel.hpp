/**
 * @file hvs_channel.hpp
 * @brief What both boards' HVS code shares: the channel taken over, and
 *        showing display lists on it from the kernel's part of display
 *        list memory.
 *
 * Each board's `Hvs` finds the running channel that feeds an HDMI port,
 * picks where its own display list memory goes (`hvs_region.hpp`), and
 * builds its planes' lists; this part shows those lists, the background,
 * and the firmware's list again, and paces frames by the channel's frame
 * count.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_HVS_CHANNEL_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_HVS_CHANNEL_HPP_

#include "boards/raspberry-pi/display/hvs_region.hpp"
#include "boards/raspberry-pi/display/mode_setter.hpp"
#include "boards/raspberry-pi/display/refusal.hpp"
#include "core/hdmi/video_modes.hpp"
#include "boards/raspberry-pi/display/register_address.hpp"

#include <chrono>
#include <cstdint>
#include <optional>
#include <span>

namespace kms {

/** @brief A running channel found feeding an HDMI port. */
struct FoundChannel {
  /// The HDMI port it feeds: `0` for HDMI0, `1` for HDMI1; `0` by default.
  /// The mode setter works on this port.
  unsigned port = 0;
  unsigned channel = 0;          ///< The channel's number, from `0`; `0` by default.
  Size size;                     ///< Its mode's size, more than `0` by `0`.
};

/** @brief The HVS channel the picture is shown on. */
class HvsChannel : public ScanoutChannel {
public:
  HvsChannel(const HvsChannel &) = delete;
  HvsChannel &operator=(const HvsChannel &) = delete;
  HvsChannel(HvsChannel &&) = delete;
  HvsChannel &operator=(HvsChannel &&) = delete;

  /**
   * @brief The HDMI port the channel feeds.
   * @return `0` for HDMI0, `1` for HDMI1; `0` before it is found.
   */
  [[nodiscard]] unsigned Port() const { return m_nPort; }

  /**
   * @brief The channel taken over.
   * @return Its number; `0` before it is found.
   */
  [[nodiscard]] unsigned Channel() const { return m_nChannel; }

  /**
   * @brief The mode's width.
   * @return Pixels a line; `0` before the channel is found.
   */
  [[nodiscard]] unsigned Width() const { return m_Size.width; }

  /**
   * @brief The mode's height.
   * @return Lines; `0` before the channel is found.
   */
  [[nodiscard]] unsigned Height() const { return m_Size.height; }

  /**
   * @brief Shows just the black background from the next frame on: a list
   *        of one end word. Nothing before the channel is taken over.
   */
  void ShowBackground();

  /**
   * @brief The channel's frame count.
   * @return The count, `0` to `63`, moving on with each frame and wrapping.
   */
  [[nodiscard]] virtual unsigned FrameCount() const = 0;

  /**
   * @brief Waits until the frame count moves on, holding the core.
   * @param from The count waited past, `0` to `63`.
   * @param timeout The longest wait.
   * @return `false` on a time out; a caller that only waits for good
   *         measure leaves it. `true` once it moved.
   */
  bool WaitForChange(unsigned from, std::chrono::milliseconds timeout) const;

  /**
   * @brief What refused as the board's `Hvs::Attach()` last ran, for the
   *        warning `DisplayCore::Attach()` logs (`WriteRefusals()`).
   * @return Each port's refusal and the HVS's; all `Refusal::kNone` before
   *         the first `Attach()` and after one that took a port and refused
   *         nothing.
   */
  [[nodiscard]] const Refusals &LastRefusals() const { return m_Refusals; }

  /**
   * @brief Hands the channel back to the firmware's list, when the picture
   *        falls back to the framebuffer (`Pi4Video::SetViewKms`); shows the
   *        background if the firmware ran none on it. Nothing before the
   *        channel is taken over.
   */
  void Restore();

protected:
  /**
   * @brief The HVS at an address.
   * @param base Its first register, from the board's `regs.hpp`.
   */
  explicit HvsChannel(Mmio base) : m_Base(base) {}
  ~HvsChannel() = default;

  /**
   * @brief The HVS's first register.
   * @return Its address.
   */
  [[nodiscard]] Mmio Base() const { return m_Base; }

  /**
   * @brief A word of display list memory.
   * @param index The word's index, `0` to `4095` (`hvs::DlistWords`).
   * @return Its address: `hvs::DlistOffset` and `4` bytes a word from the
   *         base.
   */
  [[nodiscard]] Mmio ListWord(unsigned index) const;

  /**
   * @brief Notes the channel found running, and that nothing refused its
   *        port.
   * @param found The channel, the port it feeds and its size.
   */
  void TakeOver(const FoundChannel &found);

  /** @brief Forgets what refused before, as the board's `Hvs::Attach()` starts. */
  void ClearRefusals() { m_Refusals = {}; }

  /**
   * @brief Notes what refused the HVS as a whole, for `LastRefusals()`.
   * @param why The check that refused.
   * @return `false`, which the board's `Hvs::Attach()` returns.
   */
  bool Refuse(Refusal why) {
    m_Refusals.hvs = why;
    return false;
  }

  /**
   * @brief Notes what refused a port, for `LastRefusals()`.
   * @param port `0` for HDMI0, `1` for HDMI1.
   * @param why The check that refused.
   * @return `false`, which the board's `Hvs::FindChannel()` returns.
   */
  bool RefusePort(unsigned port, Refusal why) {
    m_Refusals.ports.at(port) = why;
    return false;
  }

  /**
   * @brief Notes the mode's new size, once the channel restarts for it.
   * @param size The size.
   */
  void SetSize(const Size &size) { m_Size = size; }

  /**
   * @brief Takes its display list memory and puts the filter kernels in it.
   * @param region The region, clear of the firmware's lists.
   * @param firmware_list The firmware's list on the channel, its first
   *        word, for `Restore()`; `std::nullopt` if the firmware runs none
   *        on it (`Hvs::AttachCold` on the Pi 5).
   */
  void UseRegion(const ListRegion &region, std::optional<std::uint32_t> firmware_list);

  /**
   * @brief Whether the channel was taken over.
   * @return `true` once `UseRegion()` ran, `false` before.
   */
  [[nodiscard]] bool Attached() const { return m_bAttached; }

  /**
   * @brief The display list memory it uses.
   * @return Its layout.
   */
  [[nodiscard]] const ListRegion &Region() const { return m_Region; }

  /**
   * @brief Writes a list to the next slot and shows it from the next frame;
   *        the list is in memory before the channel points at it.
   * @param words The list, up to `ListRegion::kSlotWords`.
   */
  void ShowList(std::span<const std::uint32_t> words);

  /**
   * @brief Points the channel at a display list, from the next frame on.
   * @param start The list's first word in display list memory.
   */
  virtual void PointChannelAt(unsigned start) = 0;

private:
  Mmio m_Base;                           ///< The HVS's first register.
  unsigned m_nPort = 0;                  ///< The HDMI port fed, `0` or `1`; `0` at the start.
  unsigned m_nChannel = 0;               ///< The channel taken over; `0` at the start.
  Size m_Size;                           ///< Its mode's size; none at the start.
  /// The firmware's list on it, its first word, to restore; none at the
  /// start and on a channel the firmware doesn't run.
  std::optional<std::uint32_t> m_FirmwareList;
  ListRegion m_Region;                   ///< The display list memory it uses.
  bool m_bAttached = false;              ///< Whether the channel was taken over; `false` at the start.
  /// What refused as `Hvs::Attach()` last ran; nothing at the start.
  Refusals m_Refusals;
};

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_HVS_CHANNEL_HPP_
