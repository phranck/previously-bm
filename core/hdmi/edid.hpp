/**
 * @file edid.hpp
 * @brief What a display's EDID says it takes.
 *
 * The drivers read the base block and up to three extensions, and take
 * from them whether the base block is valid, whether the display is an
 * HDMI sink, which CTA-861 video modes it lists, and its detailed timings,
 * the first of which is its preferred mode.
 *
 * Sources:
 *  - VESA Enhanced EDID 1.4: the base block's header, checksum and
 *    extension count, its four 18-byte descriptors from byte `54`, and the
 *    first detailed timing being the preferred mode from EDID 1.4 on, or
 *    when bit `1` of byte `24` says so.
 *  - CTA-861: the extension's video and HDMI vendor data blocks, and its
 *    detailed timings from the offset in byte `2`.
 *  - Linux, `include/drm/drm_edid.h` (`struct detailed_pixel_timing`) and
 *    `drivers/gpu/drm/drm_edid.c` (`drm_mode_detailed()`,
 *    `add_detailed_modes()`): how a descriptor's fields are split, and that
 *    a sync running past the blanking is cut short.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_HDMI_EDID_HPP_
#define PRVSLY_CORE_HDMI_EDID_HPP_

#include "core/hdmi/timing.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace kms {

/// The bytes of one EDID block: `128`. `ReadEdid()` asks its reader for one
/// block at a time, and `EdidBytes` and `ParseEdid()` find each block at a
/// multiple of it.
constexpr std::size_t kEdidBlockBytes = 128;
/// The blocks the drivers read: `4`, the base block and up to three
/// extensions. `ReadEdid()` stops after it, `ParseEdid()` reads no further,
/// and `EdidBytes` and `Edid::kDetailedMax` make room for that many. A
/// display's further extensions, and their modes and timings, are left out.
constexpr std::size_t kEdidBlocksMax = 4;
/// The base block's byte that counts the extensions after it: byte `126`.
/// `ReadEdid()` reads as many extensions as it counts, up to three, and
/// `ParseEdid()` as many as it counts and were read.
constexpr std::size_t kEdidExtensionsByte = 126;
/// The base block's 18-byte descriptors, each a detailed timing or not:
/// `4`, from byte `54`. `ParseEdid()` reads that many, and
/// `Edid::kDetailedMax` counts them.
constexpr std::size_t kEdidBaseDescriptors = 4;
/// The most detailed timings a CTA extension has room for: `6`, the bytes
/// from byte `4` up to the checksum taken `18` at a time, which `edid.cpp`
/// checks. `Edid::kDetailedMax` counts that many for each extension.
constexpr std::size_t kEdidCtaTimingsMax = 6;

/// An EDID as the drivers read it, block after block, base block first:
/// `512` bytes, room for `kEdidBlocksMax` blocks. `ReadEdid()` fills one in
/// (`DisplayEdid::bytes`); bytes past the blocks read stay `0`.
using EdidBytes = std::array<std::uint8_t, kEdidBlockBytes * kEdidBlocksMax>;

/**
 * @brief What the display says it takes.
 *
 * `ParseEdid()` fills it in. The firmware reader logs it (`ReadDisplayEdid`
 * in `boards/raspberry-pi/display/firmware.cpp`), and the mode setter keeps
 * one for its port (`HdmiModeSetter::GetEdid` in `mode_setter.cpp`), from
 * which `RequestedMode()` and `ChooseMode()` choose.
 */
struct Edid {
  /// The most video modes noted: `64`. A display that lists more has the
  /// rest left out, so `Supports()` doesn't find them.
  static constexpr std::size_t kVicsMax = 64;
  /// The most detailed timings: `22`, the base block's `4` and `6` for each
  /// of three CTA extensions, so every timing read fits.
  static constexpr std::size_t kDetailedMax = kEdidBaseDescriptors + (kEdidBlocksMax - 1) * kEdidCtaTimingsMax;

  /// `true` if the base block has its header and a good checksum; `false`,
  /// the default, otherwise. An EDID that isn't valid has no modes or
  /// timings, and `ChooseMode()` chooses nothing for it. For HDMI0 the
  /// firmware reader then asks again with the older tag
  /// (`ReadDisplayEdid`), and the log calls the sink `"not valid"`.
  bool valid = false;
  /// `true` for an HDMI sink, whose CTA extension has the vendor data block
  /// with the OUI `00-0C-03`; `false`, the default, for a DVI sink. The mode
  /// setter sends an HDMI sink limited range RGB in HDMI mode with the AVI
  /// InfoFrame, and a DVI sink full range RGB in DVI mode
  /// (`HdmiModeSetter::Apply`, through `WriteCscRows` and `StartHdmiOrDvi`
  /// in `hdmi.cpp`). The log calls the sink `"HDMI"` or `"DVI"`.
  bool hdmi = false;
  /// The video modes listed, from `0` to `kVicsMax`; `0` by default. The
  /// first `vic_count` of `vics` hold them, and the log shows the count.
  std::size_t vic_count = 0;
  /// Their CTA-861 video identification codes, in the EDID's order, each
  /// from `0` to `127` with the native flag left out; `0` past
  /// `vic_count`, and by default. `Supports()` looks through them.
  std::array<std::uint8_t, kVicsMax> vics{};
  /// The detailed timings read, from `0` to `kDetailedMax`; `0` by default.
  /// The first `detailed_count` of `detailed` hold them, and the log shows
  /// the count.
  std::size_t detailed_count = 0;
  /// The detailed timings, in the EDID's order, the base block's first; a
  /// default `Timing` past `detailed_count`, and by default. Interlaced and
  /// stereo ones are left out, as the kernel shows neither, and so are those
  /// narrower or shorter than `64` or without a sync. One that is a CTA mode
  /// the kernel knows carries its VIC. The log shows each one.
  std::array<Timing, kDetailedMax> detailed{};
  /// `true` if `detailed[0]` is the display's preferred mode: a timing was
  /// read, and the EDID is 1.4 or later or bit `1` of its byte `24` says so.
  /// `false`, the default, otherwise. With it `PreferredMode()` gives
  /// `detailed[0]`, which the automatic resolution runs (`RequestedMode()`),
  /// and the log marks that timing `", preferred"`.
  bool first_is_preferred = false;

  /**
   * @brief Whether the display lists a video mode.
   *
   * `ChooseMode()` takes a known mode only if the display lists it.
   *
   * @param vic The mode's CTA-861 video identification code, any; one above
   *        `127` is never listed.
   * @return `true` if it is among the first `vic_count` of `vics`, `false`
   *         otherwise.
   */
  [[nodiscard]] bool Supports(unsigned vic) const;

  /**
   * @brief The detailed timings read.
   * @return The first `detailed_count` of `detailed`, at most `kDetailedMax`;
   *         empty if none was read. The firmware reader logs each.
   */
  [[nodiscard]] std::span<const Timing> DetailedModes() const;

  /**
   * @brief The display's preferred mode.
   * @return `detailed[0]` if `first_is_preferred` is `true` and a timing was
   *         read; `std::nullopt` otherwise. `RequestedMode()` runs it when
   *         the resolution is automatic.
   */
  [[nodiscard]] std::optional<Timing> PreferredMode() const;
};

/**
 * @brief Reads what an EDID says.
 *
 * `ReadEdid()` calls it with the blocks its reader gave.
 *
 * @param edid The EDID's bytes, base block first.
 * @param blocks How many of its blocks were read, from `0`. `0` gives an
 *        EDID that isn't valid, and more than `kEdidBlocksMax` count as
 *        `kEdidBlocksMax`.
 * @return The display's EDID; not valid, and without modes or timings, if
 *         no block was read or the base block's header or checksum is
 *         wrong. Extensions that aren't CTA-861's or whose checksum is wrong
 *         are left out.
 */
Edid ParseEdid(const EdidBytes &edid, std::size_t blocks);

/// One block of an EDID as a reader fills it in: `kEdidBlockBytes` bytes
/// inside `DisplayEdid::bytes`.
using EdidBlockSpan = std::span<std::uint8_t, kEdidBlockBytes>;

/** @brief The EDID read from a display, and what it says. */
struct DisplayEdid {
  EdidBytes bytes{};             ///< The blocks read, base block first; all `0` by default.
  /// How many were read, from `0` to `kEdidBlocksMax`; `0` by default.
  std::size_t blocks = 0;
  /// What they say; not valid without blocks. The mode setter chooses modes
  /// from it, and HDMI or DVI by it.
  Edid edid;
};

/**
 * @brief Reads a display's EDID block by block, and what it says.
 *
 * The base block first, then as many extensions as its
 * `kEdidExtensionsByte` announces, up to `kEdidBlocksMax` blocks in all.
 * The first block the reader doesn't give ends the reading. The firmware
 * reader (`ReadDisplayEdid` in `boards/raspberry-pi/display/firmware.cpp`)
 * and the DDC reader of the Pi 5 both read through it.
 *
 * @tparam ReadBlock A callable `bool(std::size_t number, EdidBlockSpan
 *         block)`, which fills in block `number`, from `0`, and returns
 *         `true`, or returns `false` if it has no such block.
 * @param read_block The reader.
 * @return The blocks read and what they say; `0` blocks and not valid if
 *         the reader gives no base block.
 */
template <typename ReadBlock>
DisplayEdid ReadEdid(ReadBlock &&read_block) {
  DisplayEdid read;
  const std::span<std::uint8_t> bytes{read.bytes};
  for (std::size_t block = 0; block < kEdidBlocksMax; block++) {
    if (block != 0 && block > read.bytes.at(kEdidExtensionsByte)) {
      break;
    }
    if (!read_block(block, bytes.subspan(block * kEdidBlockBytes).template first<kEdidBlockBytes>())) {
      break;
    }
    read.blocks = block + 1;
  }
  read.edid = ParseEdid(read.bytes, read.blocks);
  return read;
}

}  // namespace kms

#endif  // PRVSLY_CORE_HDMI_EDID_HPP_
