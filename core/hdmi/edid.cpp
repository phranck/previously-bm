/**
 * @file edid.cpp
 * @brief Reading the EDID: see `edid.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/hdmi/edid.hpp"

#include "core/bits/bits.hpp"
#include "core/hdmi/checksum.hpp"
#include "core/hdmi/video_modes.hpp"
#include "core/memory/span_at.hpp"

#include <algorithm>

namespace kms {

namespace {

using prvsly::At;

/// The base block's first 8 bytes: `0x00`, six times `0xFF`, `0x00`.
/// `ParseEdid()` takes an EDID that doesn't start with them as not valid.
constexpr std::array<std::uint8_t, 8> kEdidHeader = {0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00};
/// The base block's byte holding the EDID revision, the x of 1.x: byte
/// `19`.
constexpr std::size_t kRevisionByte = 19;
/// The revision from which the first detailed timing is always the
/// preferred mode: `4`, EDID 1.4. `ParseEdid()` sets
/// `Edid::first_is_preferred` for it and every later revision.
constexpr unsigned kRevisionPreferredAlways = 4;
/// The base block's feature support byte: byte `24`.
constexpr std::size_t kFeaturesByte = 24;
/// Its bit `1`, which says that the first detailed timing is the preferred
/// mode. `ParseEdid()` sets `Edid::first_is_preferred` when it is set, at
/// any revision.
constexpr unsigned kFeaturePreferredTiming = 1U << 1U;
/// The base block's first descriptor: byte `54`. The `4` descriptors follow
/// one another from there.
constexpr std::size_t kBaseDescriptorsStart = 54;

// A detailed timing descriptor: the pixel clock in 10 kHz units, little
// endian, in bytes `0` and `1` (`0` for a display descriptor), the sizes
// split over a low and a high byte, and the flags in byte `17`.
/// A descriptor's bytes: `18`. `NoteDetailedTimings` steps through a run of
/// descriptors by it.
constexpr std::size_t kDescriptorBytes = 18;
constexpr std::size_t kClockLowByte = 0;           ///< The pixel clock's low byte: byte `0`.
constexpr std::size_t kClockHighByte = 1;          ///< Its high byte: byte `1`.
/// The shift of the pixel clock's high byte above its low byte: `8`.
constexpr unsigned kBitsPerByte = 8;
/// The pixel clock's unit: 10 kHz. `ReadTiming` multiplies the
/// descriptor's clock by it into `Timing::pixel_hz`.
constexpr std::uint32_t kClockUnitHz = 10000;
constexpr std::size_t kFlagsByte = 17;             ///< The flags: byte `17`.
/// Bit `7` of the flags: an interlaced timing, which `ReadTiming` leaves
/// out.
constexpr unsigned kFlagInterlaced = 1U << 7U;
/// Bits `6` and `5` of the flags: `0` for a picture that isn't stereo, any
/// other value for a stereo timing, which `ReadTiming` leaves out.
constexpr BitField kFlagStereo = {.high = 6, .low = 5};
/// Bit `2` of the flags: set if the vertical sync is active high, which
/// `ReadTiming` takes into `Timing::v_positive`.
constexpr unsigned kFlagVsyncPositive = 1U << 2U;
/// Bit `1` of the flags: set if the horizontal sync is active high, which
/// `ReadTiming` takes into `Timing::h_positive`.
constexpr unsigned kFlagHsyncPositive = 1U << 1U;
/// The smallest width and height a timing may have: `64`. `ReadTiming`
/// leaves out a timing narrower or shorter than that, as Linux leaves out
/// "tiny modes".
constexpr unsigned kTimingSizeMin = 64;

/**
 * @brief One size in a descriptor, its low bits in one byte and its high
 *        bits in another.
 *
 * Each use names all four fields; there is no default.
 */
struct SplitField {
  std::size_t low_byte;          ///< The byte holding the low bits, from `0` to `17`.
  BitField low;                  ///< Where they are in it.
  std::size_t high_byte;         ///< The byte holding the high bits, from `0` to `17`.
  BitField high;                 ///< Where they are in it, above the low bits.
};

// The sizes as `struct detailed_pixel_timing` has them, at their offsets
// from the descriptor's start.
/// Active pixels: byte `2`, with bits `7` to `4` of byte `4` above it, so
/// `0` to `4095`.
constexpr SplitField kHActive = {.low_byte = 2, .low = {7, 0}, .high_byte = 4, .high = {7, 4}};
/// Blanking pixels: byte `3`, with bits `3` to `0` of byte `4` above it, so
/// `0` to `4095`.
constexpr SplitField kHBlank = {.low_byte = 3, .low = {7, 0}, .high_byte = 4, .high = {3, 0}};
/// Active lines: byte `5`, with bits `7` to `4` of byte `7` above it, so `0`
/// to `4095`.
constexpr SplitField kVActive = {.low_byte = 5, .low = {7, 0}, .high_byte = 7, .high = {7, 4}};
/// Blanking lines: byte `6`, with bits `3` to `0` of byte `7` above it, so
/// `0` to `4095`.
constexpr SplitField kVBlank = {.low_byte = 6, .low = {7, 0}, .high_byte = 7, .high = {3, 0}};
/// The horizontal front porch, in pixels: byte `8`, with bits `7` and `6` of
/// byte `11` above it, so `0` to `1023`.
constexpr SplitField kHSyncOffset = {.low_byte = 8, .low = {7, 0}, .high_byte = 11, .high = {7, 6}};
/// The horizontal sync, in pixels: byte `9`, with bits `5` and `4` of byte
/// `11` above it, so `0` to `1023`.
constexpr SplitField kHSyncWidth = {.low_byte = 9, .low = {7, 0}, .high_byte = 11, .high = {5, 4}};
/// The vertical front porch, in lines: bits `7` to `4` of byte `10`, with
/// bits `3` and `2` of byte `11` above them, so `0` to `63`.
constexpr SplitField kVSyncOffset = {.low_byte = 10, .low = {7, 4}, .high_byte = 11, .high = {3, 2}};
/// The vertical sync, in lines: bits `3` to `0` of byte `10`, with bits `1`
/// and `0` of byte `11` above them, so `0` to `63`.
constexpr SplitField kVSyncWidth = {.low_byte = 10, .low = {3, 0}, .high_byte = 11, .high = {1, 0}};

/// One descriptor's bytes, `kDescriptorBytes` of them.
using Descriptor = std::span<const std::uint8_t, kDescriptorBytes>;

// A CTA extension: its tag, then its data blocks from byte `4` up to the
// offset in byte `2`. Each data block starts with a header byte holding its
// tag in bits 7:5 and its payload's length in bits 4:0.
/// A CTA-861 extension's first byte: `0x02`. `ParseEdid()` reads only the
/// extensions that start with it.
constexpr unsigned kCtaTag = 0x02;
/// The extension's byte holding where the data blocks end and the detailed
/// timings begin: byte `2`.
constexpr std::size_t kDataBlocksEndByte = 2;
/// The first data block's byte: byte `4`. `ParseCtaExtension` leaves out an
/// extension whose data blocks end before it.
constexpr std::size_t kDataBlocksStart = 4;
/// The furthest the data blocks may reach: byte `127`, the checksum.
/// `ParseCtaExtension` leaves out an extension whose data blocks end past
/// it, and reads the detailed timings up to it.
constexpr std::size_t kDataBlocksEndMax = 127;
/// A data block's header: `1` byte, before its payload.
constexpr std::size_t kDataBlockHeaderBytes = 1;
/// The header's tag is in bits `7` to `5`: the shift down to it, `5`.
constexpr unsigned kDataBlockTagShift = 5;
/// The header's payload length is in bits `4` to `0`: `0x1F`, so a payload
/// has `0` to `31` bytes.
constexpr unsigned kDataBlockLengthMask = 0x1F;
/// The tag of a video data block: `2`. `ParseCtaExtension` notes the video
/// modes it lists.
constexpr unsigned kVideoDataBlock = 2;
/// The tag of a vendor data block: `3`. `ParseCtaExtension` checks it for
/// HDMI's OUI.
constexpr unsigned kVendorDataBlock = 3;
/// A video data block's VICs are in bits `6` to `0`: `0x7F`. Bit `7` marks
/// the native one, which `NoteVideoModes` drops.
constexpr unsigned kVicMask = 0x7F;
/// The HDMI vendor block's IEEE OUI `00-0C-03`, least significant byte
/// first: `0x03`, `0x0C`, `0x00`. A vendor data block starting with it
/// makes the display an HDMI sink (`Edid::hdmi`).
constexpr std::array<std::uint8_t, 3> kHdmiOui = {0x03, 0x0C, 0x00};

static_assert(kEdidCtaTimingsMax == (kDataBlocksEndMax - kDataBlocksStart) / kDescriptorBytes,
              "a CTA extension's room for detailed timings");

/**
 * @brief One size in a descriptor.
 * @param descriptor Any descriptor.
 * @param field Where the size's bits are: one of the `SplitField`s above.
 * @return The size: the high bits above the low ones, from `0` to `4095` or
 *         `1023` or `63`, as the field has bits.
 */
unsigned ReadField(Descriptor descriptor, const SplitField &field) {
  return Get(field.high, At(descriptor, field.high_byte)) << Width(field.low) |
         Get(field.low, At(descriptor, field.low_byte));
}

/**
 * @brief The timing a descriptor holds.
 * @param descriptor Any descriptor.
 * @return The timing, with its VIC if it is a CTA mode the kernel knows and
 *         `0` otherwise; `std::nullopt` for a display descriptor, an
 *         interlaced or stereo timing, one narrower or shorter than
 *         `kTimingSizeMin`, one whose front porch fills its blanking, or one
 *         without a sync.
 */
std::optional<Timing> ReadTiming(Descriptor descriptor) {
  const std::uint32_t clock = static_cast<std::uint32_t>(At(descriptor, kClockHighByte)) << kBitsPerByte |
                              static_cast<std::uint32_t>(At(descriptor, kClockLowByte));
  const unsigned flags = At(descriptor, kFlagsByte);
  if (clock == 0 || (flags & kFlagInterlaced) != 0 || Get(kFlagStereo, flags) != 0) {
    return std::nullopt;
  }
  Timing timing;
  timing.pixel_hz = clock * kClockUnitHz;
  timing.h_active = ReadField(descriptor, kHActive);
  timing.v_active = ReadField(descriptor, kVActive);
  const unsigned h_blank = ReadField(descriptor, kHBlank);
  const unsigned v_blank = ReadField(descriptor, kVBlank);
  timing.h_front = ReadField(descriptor, kHSyncOffset);
  timing.v_front = ReadField(descriptor, kVSyncOffset);
  if (timing.h_active < kTimingSizeMin || timing.v_active < kTimingSizeMin || timing.h_front >= h_blank ||
      timing.v_front >= v_blank) {
    return std::nullopt;
  }
  // A sync running past the blanking is cut short, as Linux does.
  timing.h_sync = std::min(ReadField(descriptor, kHSyncWidth), h_blank - timing.h_front);
  timing.v_sync = std::min(ReadField(descriptor, kVSyncWidth), v_blank - timing.v_front);
  if (timing.h_sync == 0 || timing.v_sync == 0) {
    return std::nullopt;
  }
  timing.h_back = h_blank - timing.h_front - timing.h_sync;
  timing.v_back = v_blank - timing.v_front - timing.v_sync;
  timing.h_positive = (flags & kFlagHsyncPositive) != 0;
  timing.v_positive = (flags & kFlagVsyncPositive) != 0;
  timing.vic = CtaVic(timing);
  return timing;
}

/**
 * @brief Notes the detailed timings in a run of descriptors.
 * @param descriptors The descriptors, one after the other, any number of
 *        bytes; a part of one at the end is left out.
 * @param edid What the display says, the timings added to it after those it
 *        has. `Edid::kDetailedMax` is the room of the base block's
 *        descriptors and of the CTA extensions', so the timings of all of
 *        them fit.
 */
void NoteDetailedTimings(std::span<const std::uint8_t> descriptors, Edid &edid) {
  for (std::size_t at = 0; at + kDescriptorBytes <= descriptors.size(); at += kDescriptorBytes) {
    const std::optional<Timing> timing = ReadTiming(descriptors.subspan(at).first<kDescriptorBytes>());
    if (timing) {
      edid.detailed.at(edid.detailed_count) = *timing;
      edid.detailed_count++;
    }
  }
}

/**
 * @brief One block of an EDID.
 * @param bytes The EDID.
 * @param block The block's number, from `0`, the base block, to `3`.
 * @return The block's `kEdidBlockBytes` bytes.
 */
std::span<const std::uint8_t, kEdidBlockBytes> Block(const EdidBytes &bytes, std::size_t block) {
  return std::span<const std::uint8_t>{bytes}.subspan(block * kEdidBlockBytes).first<kEdidBlockBytes>();
}

/**
 * @brief Notes the video modes a video data block lists.
 * @param payload The data block's payload, `0` to `31` bytes, one code each.
 * @param edid What the display says, the modes added to it after those it
 *        has, until it holds `Edid::kVicsMax`; the rest are left out.
 */
void NoteVideoModes(std::span<const std::uint8_t> payload, Edid &edid) {
  for (const std::uint8_t code : payload) {
    if (edid.vic_count >= Edid::kVicsMax) {
      return;
    }
    edid.vics.at(edid.vic_count) = static_cast<std::uint8_t>(code & kVicMask);
    edid.vic_count++;
  }
}

/**
 * @brief Whether a vendor data block is HDMI's.
 * @param payload The data block's payload, `0` to `31` bytes.
 * @return `true` if it starts with HDMI's OUI, `kHdmiOui`; `false`
 *         otherwise, and for a payload shorter than the OUI.
 */
bool IsHdmiVendorBlock(std::span<const std::uint8_t> payload) {
  return payload.size() >= kHdmiOui.size() && std::ranges::equal(payload.first(kHdmiOui.size()), kHdmiOui);
}

/**
 * @brief Reads the data blocks and detailed timings of a CTA extension.
 *
 * An extension whose data blocks end before `kDataBlocksStart` or past
 * `kDataBlocksEndMax` adds nothing. A data block running past their end
 * ends the reading of them.
 *
 * @param bytes The EDID.
 * @param block The extension's block number, from `1` to `3`.
 * @param edid What the display says, its video modes, whether it is an
 *        HDMI sink, and its detailed timings added to it.
 */
void ParseCtaExtension(const EdidBytes &bytes, std::size_t block, Edid &edid) {
  const std::size_t base = block * kEdidBlockBytes;
  const std::size_t end = bytes.at(base + kDataBlocksEndByte);
  if (end < kDataBlocksStart || end > kDataBlocksEndMax) {
    return;
  }
  // The detailed timings follow the data blocks, up to the checksum.
  NoteDetailedTimings(std::span<const std::uint8_t>{bytes}.subspan(base + end, kDataBlocksEndMax - end), edid);
  for (std::size_t at = kDataBlocksStart; at < end;) {
    const unsigned header = bytes.at(base + at);
    const unsigned tag = header >> kDataBlockTagShift;
    const std::size_t length = header & kDataBlockLengthMask;
    if (at + kDataBlockHeaderBytes + length > end) {
      break;
    }
    const std::span<const std::uint8_t> payload =
        std::span<const std::uint8_t>{bytes}.subspan(base + at + kDataBlockHeaderBytes, length);
    if (tag == kVideoDataBlock) {
      NoteVideoModes(payload, edid);
    } else if (tag == kVendorDataBlock) {
      edid.hdmi = edid.hdmi || IsHdmiVendorBlock(payload);
    }
    at += kDataBlockHeaderBytes + length;
  }
}

}  // namespace

bool Edid::Supports(unsigned vic) const {
  const auto listed = static_cast<std::ptrdiff_t>(std::min(vic_count, kVicsMax));
  const auto *end = std::next(vics.begin(), listed);
  return std::find(vics.begin(), end, vic) != end;
}

std::span<const Timing> Edid::DetailedModes() const {
  return std::span<const Timing>{detailed}.first(std::min(detailed_count, kDetailedMax));
}

std::optional<Timing> Edid::PreferredMode() const {
  if (!first_is_preferred || detailed_count == 0) {
    return std::nullopt;
  }
  return detailed.front();
}

Edid ParseEdid(const EdidBytes &bytes, std::size_t blocks) {
  Edid edid;
  const std::size_t present = std::min(blocks, kEdidBlocksMax);
  if (present == 0 || !std::equal(kEdidHeader.begin(), kEdidHeader.end(), bytes.begin()) ||
      ByteSum(Block(bytes, 0)) != 0) {
    return edid;
  }
  edid.valid = true;
  NoteDetailedTimings(Block(bytes, 0).subspan(kBaseDescriptorsStart, kEdidBaseDescriptors * kDescriptorBytes), edid);
  const std::size_t extensions = std::min<std::size_t>(bytes.at(kEdidExtensionsByte), present - 1);
  for (std::size_t block = 1; block <= extensions; block++) {
    if (bytes.at(block * kEdidBlockBytes) == kCtaTag && ByteSum(Block(bytes, block)) == 0) {
      ParseCtaExtension(bytes, block, edid);
    }
  }
  // The first timing read is the preferred one: a timing the kernel leaves
  // out, an interlaced one say, passes it on to the next.
  edid.first_is_preferred = edid.detailed_count != 0 && (bytes.at(kRevisionByte) >= kRevisionPreferredAlways ||
                                                         (bytes.at(kFeaturesByte) & kFeaturePreferredTiming) != 0);
  return edid;
}

}  // namespace kms
