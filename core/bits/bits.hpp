/**
 * @file bits.hpp
 * @brief Named bit fields of the display hardware's 32-bit words.
 *
 * Registers and display list words are 32 bits wide on both boards. A
 * field is declared once, with its bits, and every value written into it
 * or read from it goes through that declaration, so a field's position is
 * never repeated as a shift and a mask at the place that uses it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_BITS_BITS_HPP_
#define PRVSLY_CORE_BITS_BITS_HPP_

#include <cstdint>

namespace kms {

/**
 * @brief Bits high down to low of a 32-bit word.
 *
 * The display drivers declare their registers' and display list's fields
 * this way (`boards/raspberry-pi/display/hdmi_fields.hpp`, `hvs_fields.hpp`,
 * `pv_fields.hpp`, `pi4/regs.hpp`, `pi5/regs.hpp`), and so do the EDID and
 * TMDS code in `core/hdmi` (`edid.cpp`, `tmds.hpp`). A field has no default:
 * each declaration names both its bits.
 */
struct BitField {
  /// The field's highest bit, from `0` to `31`, and never below `low`.
  /// `Width()`, `Mask()`, `Put()`, `Get()` and `FieldMax()` take the field's
  /// bits from `low` up to this one.
  unsigned high;
  /// The field's lowest bit, from `0` up to `high`. `Put()` shifts a value up
  /// by it, and `Get()` shifts a word's field down by it.
  unsigned low;
};

/// The bits of a register or display list word: `32`. `Mask()` gives a field
/// this wide every bit of the word directly, because shifting a
/// `std::uint32_t` by `32` is undefined (SEI CERT INT34-C).
constexpr unsigned kWordBits = 32;

/// The bytes of a register or display list word: `4`, the size of a
/// `std::uint32_t`. It is the step from one register to the next and from
/// one display list word to the next. The HDMI driver steps through an
/// InfoFrame's registers and the color space converter's rows by it
/// (`WriteInfoFrame` and `WriteCscRows` in
/// `boards/raspberry-pi/display/hdmi.cpp`), and the Pi 5's mode setter through
/// its PHY's registers (`ModeSetter::SetPhy` in
/// `boards/raspberry-pi/display/pi5/mode_setting.cpp`). The HVS finds a
/// display list word by it (`HvsChannel::ListWord` in
/// `boards/raspberry-pi/display/hvs_channel.cpp`), and the Pi 4 counts its
/// line buffer memory in its words (`LbmWords` in
/// `boards/raspberry-pi/display/pi4/list_entry.cpp`).
constexpr unsigned kWordBytes = sizeof(std::uint32_t);

/**
 * @brief How many bits a field has.
 * @param field Any field.
 * @return Its width, from `1` to `32`.
 */
constexpr unsigned Width(BitField field) { return field.high - field.low + 1; }

/**
 * @brief The field's bits, set, in place.
 * @param field Any field.
 * @return A word with exactly the field's bits set, from bit `low` to bit
 *         `high`, and every other bit clear.
 */
constexpr std::uint32_t Mask(BitField field) {
  const unsigned width = Width(field);
  const std::uint32_t ones = width >= kWordBits ? ~std::uint32_t{0} : (std::uint32_t{1} << width) - 1;
  return ones << field.low;
}

/**
 * @brief A value placed in a field.
 * @param field Any field.
 * @param value Any value. Its bits beyond the field's width are dropped, so a
 *              value above `FieldMax()` keeps only its low bits.
 * @return A word holding @p value in @p field and `0` elsewhere.
 */
constexpr std::uint32_t Put(BitField field, std::uint32_t value) {
  return (value << field.low) & Mask(field);
}

/**
 * @brief What a word holds in a field.
 * @param field Any field.
 * @param word Any word, as read from a register or a display list.
 * @return The field's value, shifted down to bit `0`, from `0` to
 *         `FieldMax()`.
 */
constexpr std::uint32_t Get(BitField field, std::uint32_t word) {
  return (word & Mask(field)) >> field.low;
}

/**
 * @brief The largest value a field holds.
 * @param field Any field.
 * @return All of the field's bits set, shifted down to bit `0`: `1` for a
 *         field of one bit, up to `0xffffffff` for one of `32`.
 */
constexpr std::uint32_t FieldMax(BitField field) { return Mask(field) >> field.low; }

/**
 * @brief A single bit set.
 * @param bit The bit's number, from `0` to `31`.
 * @return A word with only that bit set.
 */
constexpr std::uint32_t Bit(unsigned bit) { return std::uint32_t{1} << bit; }

}  // namespace kms

#endif  // PRVSLY_CORE_BITS_BITS_HPP_
