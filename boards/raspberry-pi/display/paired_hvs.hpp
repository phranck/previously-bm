/**
 * @file paired_hvs.hpp
 * @brief The HVS of one HDMI output, paired with the other output's, so the
 *        two keep their memory clear of each other.
 *
 * With a picture on each HDMI output there are two `Hvs`, one for each
 * channel, on one HVS. Each board's `Hvs` derives from `PairedHvs` and asks
 * the paired one, while it is taken over, for its list region
 * (`PairedRegion()`) and its plane's memory (`Paired()`), and places its own
 * clear of them. `DisplayCore::PairHvs()` pairs them before the second
 * output is taken over (`av::SecondScreen::Show()`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PAIRED_HVS_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PAIRED_HVS_HPP_

#include "boards/raspberry-pi/display/hvs_channel.hpp"
#include "boards/raspberry-pi/display/hvs_region.hpp"
#include "boards/raspberry-pi/display/memory_areas.hpp"
#include "boards/raspberry-pi/display/register_address.hpp"

namespace kms {

/**
 * @brief An HVS channel that may be paired with the other HDMI output's.
 * @tparam Board The board's `Hvs`, which derives from this.
 */
template <typename Board>
class PairedHvs : public HvsChannel {
public:
  PairedHvs(const PairedHvs &) = delete;
  PairedHvs &operator=(const PairedHvs &) = delete;
  PairedHvs(PairedHvs &&) = delete;
  PairedHvs &operator=(PairedHvs &&) = delete;

  /**
   * @brief Pairs it with the HVS of the other HDMI output, both ways.
   *
   * From then on each takes its list region clear of the other's as it is
   * taken over, and its plane's memory clear of the other's plane as it
   * shows one. Called before either is taken over
   * (`DisplayCore::PairHvs()`); a later pairing replaces an earlier one, and
   * pairing it with itself does nothing.
   *
   * @param other The other output's, not this one; it outlives the pairing
   *        or unpairs as it goes (`~PairedHvs()`).
   */
  void Pair(Board &other) {
    PairedHvs &partner = other;
    if (&partner == this) {
      return;
    }
    Unpair();
    partner.Unpair();
    m_pOther = &other;
    partner.m_pOther = static_cast<Board *>(this);
  }

protected:
  /** @brief Unpairs it from the other output's, if paired. */
  ~PairedHvs() { Unpair(); }

  /**
   * @brief The other output's HVS, while it is taken over.
   * @return It; `nullptr` while there is none, or it isn't taken over.
   */
  [[nodiscard]] const Board *Paired() const {
    const PairedHvs *other = m_pOther;
    return other != nullptr && other->Attached() ? m_pOther : nullptr;
  }

  /**
   * @brief The display list words the other output's region takes, for
   *        `ListRegion::FindBase()`.
   * @return Its region while it is taken over; an area of size `0`
   *         otherwise.
   */
  [[nodiscard]] Area PairedRegion() const {
    const PairedHvs *other = Paired();
    return other != nullptr ? other->Region().Words() : Area{};
  }

private:
  /// Only the board's `Hvs` makes one.
  friend Board;

  /**
   * @brief The HVS at an address, paired with none.
   * @param base Its first register, from the board's `regs.hpp`.
   */
  explicit PairedHvs(Mmio base) : HvsChannel(base) {}

  /** @brief Ends the pairing on both sides; nothing while unpaired. */
  void Unpair() {
    if (m_pOther != nullptr) {
      static_cast<PairedHvs &>(*m_pOther).m_pOther = nullptr;
      m_pOther = nullptr;
    }
  }

  /// The other HDMI output's HVS, whose memory this one keeps clear of;
  /// `nullptr` at the start and while there is none.
  Board *m_pOther = nullptr;
};

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PAIRED_HVS_HPP_
