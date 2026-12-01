//
// hdmi_test.cpp
//
// Tests of core/hdmi: the EDID, its detailed timings and the limits of its
// CTA extension, the byte checksum, comparing timings, choosing the mode, the AVI and audio
// InfoFrames and the audio clock.
//
// The detailed timings are VESA DMT and CTA-861 modes as Linux lists them
// (drivers/gpu/drm/drm_edid.c, drm_dmt_modes and edid_cea_modes_1), written
// out by hand in EDID's descriptor layout.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/hdmi/audio_clock.hpp"
#include "core/hdmi/checksum.hpp"
#include "core/hdmi/edid.hpp"
#include "core/hdmi/infoframe.hpp"
#include "core/hdmi/video_modes.hpp"
#include "core/hdmi/timing.hpp"
#include "core/settings/settings.h"
#include "core/testing/check.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>

namespace {

using prvsly::test::Check;

// The rate Previous's port asks displays for.
constexpr double kDisplayHz = 60.0;
// The other CTA rate, which the nearest mode is chosen for as well.
constexpr double kFiftyHz = 50.0;
// The NeXT's own refresh, between the modes' and nearer 60 Hz.
constexpr double kNextHz = 68.0;

constexpr std::size_t kBlock = kms::kEdidBlockBytes;

// Sets block NUMBER's last byte so that the block adds up to 0.
void Seal(kms::EdidBytes &bytes, std::size_t number) {
  const std::span<std::uint8_t> block = std::span<std::uint8_t>{bytes}.subspan(number * kBlock, kBlock);
  block.back() = 0;
  block.back() = kms::ChecksumFor(block);
}

// A base block and a CTA extension listing VICS, with an HDMI vendor block
// if HDMI.
void MakeEdid(kms::EdidBytes &bytes, std::span<const std::uint8_t> vics, bool hdmi) {
  bytes.fill(0);
  constexpr std::array<std::uint8_t, 8> kHeader = {0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0};
  std::copy(kHeader.begin(), kHeader.end(), bytes.begin());
  bytes.at(18) = 1;  // EDID 1.3
  bytes.at(19) = 3;
  bytes.at(kms::kEdidExtensionsByte) = 1;
  Seal(bytes, 0);

  std::size_t at = kBlock;
  bytes.at(at) = 0x02;  // CTA extension
  bytes.at(at + 1) = 3;
  at += 4;
  bytes.at(at++) = static_cast<std::uint8_t>((2U << 5U) | vics.size());  // video data block
  for (const std::uint8_t vic : vics) {
    bytes.at(at++) = vic;
  }
  if (hdmi) {
    constexpr std::array<std::uint8_t, 6> kVendorBlock = {(3U << 5U) | 5U, 0x03, 0x0C, 0x00, 0x10, 0x00};
    for (const std::uint8_t byte : kVendorBlock) {
      bytes.at(at++) = byte;  // the HDMI OUI, physical address 1.0.0.0
    }
  }
  bytes.at(kBlock + 2) = static_cast<std::uint8_t>(at - kBlock);  // no detailed timings follow
  Seal(bytes, 1);
}

void TestChecksum() {
  constexpr std::array<std::uint8_t, 4> kBytes = {0x10, 0x20, 0xF0, 0x00};
  Check(kms::ByteSum(kBytes) == 0x20, "checksum", "the sum of 0x10, 0x20, 0xF0 is 0x20 modulo 256");
  Check(kms::ChecksumFor(kBytes) == 0xE0, "checksum", "0xE0 makes them add up to 0");
  Check(kms::ChecksumFor(std::array<std::uint8_t, 2>{}) == 0, "checksum", "zeros need 0");
}

void TestEdid() {
  kms::EdidBytes bytes{};
  constexpr std::array<std::uint8_t, 5> kVics = {0x80 | 16, 31, 4, 19, 2};
  MakeEdid(bytes, kVics, true);
  kms::Edid edid = kms::ParseEdid(bytes, 2);
  Check(edid.valid && edid.hdmi, "edid", "valid, HDMI");
  Check(edid.vic_count == 5 && edid.Supports(16) && edid.Supports(31) && !edid.Supports(17), "edid",
        "video data block, native bit ignored");

  MakeEdid(bytes, kVics, false);
  edid = kms::ParseEdid(bytes, 2);
  Check(edid.valid && !edid.hdmi, "edid", "no HDMI vendor block: DVI");

  Check(edid.detailed_count == 0 && !edid.PreferredMode(), "edid", "no detailed timings, no preferred mode");

  bytes.at(20) ^= 1U;  // breaks the base block's checksum
  edid = kms::ParseEdid(bytes, 2);
  Check(!edid.valid, "edid", "bad checksum refused");
}

using Descriptor = std::array<std::uint8_t, 18>;

// DMT 0x10, 1024x768 at 60 Hz: 65 MHz; 1024 + 24 + 136 + 160; 768 + 3 + 6 +
// 29; both syncs negative.
constexpr Descriptor kDmt1024x768 = {0x64, 0x19, 0x00, 0x40, 0x41, 0x00, 0x26, 0x30, 0x18,
                                     0x88, 0x36, 0x00, 0, 0, 0, 0, 0, 0x18};
// DMT 0x51, 1366x768 at 60 Hz: 85.5 MHz; 1366 + 70 + 143 + 213; 768 + 3 + 3
// + 24; both syncs positive.
constexpr Descriptor kDmt1366x768 = {0x66, 0x21, 0x56, 0xAA, 0x51, 0x00, 0x1E, 0x30, 0x46,
                                     0x8F, 0x33, 0x00, 0, 0, 0, 0, 0, 0x1E};
// CTA-861 VIC 16, 1920x1080 at 60 Hz: 148.5 MHz; 1920 + 88 + 44 + 148; 1080
// + 4 + 5 + 36; both syncs positive.
constexpr Descriptor kCta1080p60 = {0x02, 0x3A, 0x80, 0x18, 0x71, 0x38, 0x2D, 0x40, 0x58,
                                    0x2C, 0x45, 0x00, 0, 0, 0, 0, 0, 0x1E};
// A display descriptor (pixel clock 0): the display's name.
constexpr Descriptor kNameDescriptor = {0, 0, 0, 0xFC, 0, 'N', 'e', 'X', 'T', '\n',
                                        ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '};

constexpr std::size_t kDescriptorsStart = 54;
constexpr std::size_t kRevisionByte = 19;
constexpr std::size_t kFeaturesByte = 24;
constexpr std::size_t kFlagsByte = 17;

void Put(kms::EdidBytes &bytes, std::size_t offset, const Descriptor &descriptor) {
  std::copy(descriptor.begin(), descriptor.end(), std::next(bytes.begin(), static_cast<std::ptrdiff_t>(offset)));
}

// A base block of EDID 1.REVISION with FEATURES and these descriptors
// (none where null), announcing EXTENSIONS.
kms::EdidBytes BaseBlock(std::uint8_t revision, std::uint8_t features,
                         const std::array<const Descriptor *, kms::kEdidBaseDescriptors> &descriptors,
                         std::uint8_t extensions = 0) {
  kms::EdidBytes bytes{};
  constexpr std::array<std::uint8_t, 8> kHeader = {0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0};
  std::copy(kHeader.begin(), kHeader.end(), bytes.begin());
  bytes.at(18) = 1;
  bytes.at(kRevisionByte) = revision;
  bytes.at(kFeaturesByte) = features;
  for (std::size_t index = 0; index < descriptors.size(); index++) {
    if (descriptors.at(index) != nullptr) {
      Put(bytes, kDescriptorsStart + index * 18, *descriptors.at(index));
    }
  }
  bytes.at(kms::kEdidExtensionsByte) = extensions;
  Seal(bytes, 0);
  return bytes;
}

// Block NUMBER as a CTA extension with no data blocks and DESCRIPTOR as its
// first detailed timing.
void CtaExtension(kms::EdidBytes &bytes, std::size_t number, const Descriptor &descriptor) {
  const std::size_t base = number * kBlock;
  bytes.at(base) = 0x02;
  bytes.at(base + 1) = 3;
  bytes.at(base + 2) = 4;  // the detailed timings from byte 4
  Put(bytes, base + 4, descriptor);
  Seal(bytes, number);
}

bool Is(const kms::Timing &timing, std::uint32_t pixel_hz, const std::array<unsigned, 8> &sizes, bool positive,
        unsigned vic) {
  return timing.pixel_hz == pixel_hz && timing.h_active == sizes.at(0) && timing.h_front == sizes.at(1) &&
         timing.h_sync == sizes.at(2) && timing.h_back == sizes.at(3) && timing.v_active == sizes.at(4) &&
         timing.v_front == sizes.at(5) && timing.v_sync == sizes.at(6) && timing.v_back == sizes.at(7) &&
         timing.h_positive == positive && timing.v_positive == positive && timing.vic == vic;
}

bool IsDmt1024x768(const kms::Timing &timing) {
  return Is(timing, 65000000, {1024, 24, 136, 160, 768, 3, 6, 29}, false, 0);
}

bool IsVic16(const kms::Timing &timing) {
  return Is(timing, 148500000, {1920, 88, 44, 148, 1080, 4, 5, 36}, true, 16);
}

void TestDetailedTimings() {
  constexpr const char *kName = "detailed";
  kms::Edid edid = kms::ParseEdid(BaseBlock(4, 0, {&kDmt1024x768, &kNameDescriptor, &kCta1080p60, nullptr}), 1);
  Check(edid.detailed_count == 2 && edid.DetailedModes().size() == 2, kName, "two timings, the name left out");
  Check(IsDmt1024x768(edid.detailed.at(0)), kName, "DMT 1024x768 read field by field");
  Check(IsVic16(edid.detailed.at(1)), kName, "1080p60 read, and known as VIC 16");
  const std::optional<kms::Timing> preferred = edid.PreferredMode();
  Check(edid.first_is_preferred && preferred && IsDmt1024x768(*preferred), kName,
        "EDID 1.4: the first timing is the preferred mode");

  edid = kms::ParseEdid(BaseBlock(3, 0, {&kDmt1024x768, nullptr, nullptr, nullptr}), 1);
  Check(edid.detailed_count == 1 && !edid.PreferredMode(), kName, "EDID 1.3 without the feature bit: none preferred");
  edid = kms::ParseEdid(BaseBlock(3, 0x02, {&kDmt1024x768, nullptr, nullptr, nullptr}), 1);
  Check(edid.PreferredMode().has_value(), kName, "EDID 1.3 with bit 1 of byte 24: the first preferred");

  Descriptor interlaced = kCta1080p60;
  interlaced.at(kFlagsByte) |= 0x80U;
  Descriptor stereo = kCta1080p60;
  stereo.at(kFlagsByte) |= 0x40U;
  edid = kms::ParseEdid(BaseBlock(4, 0, {&interlaced, &stereo, &kDmt1024x768, nullptr}), 1);
  const std::optional<kms::Timing> after = edid.PreferredMode();
  Check(edid.detailed_count == 1 && after && IsDmt1024x768(*after), kName,
        "interlaced and stereo left out, the next timing preferred");

  // A horizontal sync of 1023 pixels, past the 320 of blanking after the
  // front porch of 24: cut to 296, leaving no back porch.
  Descriptor long_sync = kDmt1024x768;
  long_sync.at(9) = 0xFF;
  long_sync.at(11) |= 0x30U;
  edid = kms::ParseEdid(BaseBlock(4, 0, {&long_sync, nullptr, nullptr, nullptr}), 1);
  Check(edid.detailed_count == 1 && edid.detailed.at(0).h_sync == 296 && edid.detailed.at(0).h_back == 0, kName,
        "a sync past the blanking cut short");

  Descriptor tiny = kDmt1024x768;
  tiny.at(4) = 0x01;  // 0 pixels wide, 320 of blanking
  Descriptor no_sync = kDmt1024x768;
  no_sync.at(9) = 0;  // a horizontal sync of 0 pixels
  edid = kms::ParseEdid(BaseBlock(4, 0, {&tiny, &no_sync, &kDmt1024x768, nullptr}), 1);
  Check(edid.detailed_count == 1 && IsDmt1024x768(edid.detailed.at(0)), kName,
        "a timing under 64 pixels wide and one without a sync left out");

  kms::EdidBytes two = BaseBlock(4, 0, {&kDmt1024x768, nullptr, nullptr, nullptr}, 1);
  CtaExtension(two, 1, kDmt1366x768);
  edid = kms::ParseEdid(two, 2);
  Check(edid.detailed_count == 2 && edid.detailed.at(1).h_active == 1366 && edid.detailed.at(1).h_sync == 143 &&
            edid.detailed.at(1).h_positive,
        kName, "a timing in the CTA extension");
  Check(kms::ParseEdid(two, 1).detailed_count == 1, kName, "only the blocks read");
  Check(kms::ParseEdid(two, kms::kEdidBlocksMax + 5).detailed_count == 2, kName, "more blocks than there are");
  two.at(kBlock + 10) ^= 1U;
  Check(kms::ParseEdid(two, 2).detailed_count == 1, kName, "an extension with a bad checksum left out");

  kms::EdidBytes broken = BaseBlock(4, 0, {&kDmt1024x768, nullptr, nullptr, nullptr});
  broken.at(30) ^= 1U;
  Check(kms::ParseEdid(broken, 1).detailed_count == 0, kName, "a base block with a bad checksum gives none");
  Check(kms::ParseEdid(two, 0).detailed_count == 0, kName, "no blocks, none");
}

// Reads an EDID from SOURCE block by block, as a driver does, failing at
// block FAIL_AT; counts the blocks asked for in ASKED.
kms::DisplayEdid ReadFrom(const kms::EdidBytes &source, std::size_t fail_at, std::size_t &asked) {
  asked = 0;
  return kms::ReadEdid([&](std::size_t number, kms::EdidBlockSpan block) {
    asked++;
    if (number >= fail_at) {
      return false;
    }
    std::copy_n(std::next(source.begin(), static_cast<std::ptrdiff_t>(number * kBlock)), kBlock, block.begin());
    return true;
  });
}

void TestReadEdid() {
  constexpr const char *kName = "read edid";
  constexpr std::size_t kNever = kms::kEdidBlocksMax;
  kms::EdidBytes two = BaseBlock(4, 0, {&kDmt1024x768, nullptr, nullptr, nullptr}, 1);
  CtaExtension(two, 1, kDmt1366x768);
  std::size_t asked = 0;
  kms::DisplayEdid read = ReadFrom(two, kNever, asked);
  Check(read.blocks == 2 && asked == 2 && read.edid.valid && read.edid.detailed_count == 2 && read.bytes == two,
        kName, "the base block and the extension it announces, and what they say");
  read = ReadFrom(two, 1, asked);
  Check(read.blocks == 1 && read.edid.valid && read.edid.detailed_count == 1, kName,
        "an extension the reader doesn't give: the base block alone");
  read = ReadFrom(two, 0, asked);
  Check(read.blocks == 0 && asked == 1 && !read.edid.valid, kName, "no base block: nothing, not valid");

  kms::EdidBytes many = BaseBlock(4, 0, {&kDmt1024x768, nullptr, nullptr, nullptr}, 7);
  read = ReadFrom(many, kNever, asked);
  Check(read.blocks == kms::kEdidBlocksMax && asked == kms::kEdidBlocksMax, kName,
        "seven extensions announced: four blocks read");
}

void TestCtaLimits() {
  constexpr const char *kName = "cta";
  kms::EdidBytes bytes = BaseBlock(4, 0, {&kDmt1024x768, nullptr, nullptr, nullptr}, 1);
  CtaExtension(bytes, 1, kDmt1366x768);
  bytes.at(kBlock + 2) = 0;
  Seal(bytes, 1);
  Check(kms::ParseEdid(bytes, 2).detailed_count == 1, kName, "data blocks that end before byte 4: the extension left out");
  bytes.at(kBlock + 2) = 128;
  Seal(bytes, 1);
  Check(kms::ParseEdid(bytes, 2).detailed_count == 1, kName, "and so past byte 127");

  constexpr std::array<std::uint8_t, 1> kOneVic = {16};
  MakeEdid(bytes, kOneVic, true);
  bytes.at(kBlock + 4) = static_cast<std::uint8_t>((2U << 5U) | 31U);  // a video data block of 31 modes
  Seal(bytes, 1);
  kms::Edid edid = kms::ParseEdid(bytes, 2);
  Check(edid.valid && edid.vic_count == 0 && !edid.hdmi, kName,
        "a data block past the data blocks' end left out, and those after it");

  // Three video data blocks of 30 modes each, 1 to 30.
  bytes = BaseBlock(4, 0, {nullptr, nullptr, nullptr, nullptr}, 1);
  bytes.at(kBlock) = 0x02;
  bytes.at(kBlock + 1) = 3;
  std::size_t at = kBlock + 4;
  for (unsigned block = 0; block < 3; block++) {
    bytes.at(at++) = static_cast<std::uint8_t>((2U << 5U) | 30U);
    for (unsigned vic = 1; vic <= 30; vic++) {
      bytes.at(at++) = static_cast<std::uint8_t>(vic);
    }
  }
  bytes.at(kBlock + 2) = static_cast<std::uint8_t>(at - kBlock);
  Seal(bytes, 1);
  edid = kms::ParseEdid(bytes, 2);
  Check(edid.vic_count == kms::Edid::kVicsMax && edid.vics.at(kms::Edid::kVicsMax - 1) == 4, kName,
        "of 90 modes listed, the first 64 noted");
}

void TestTimings() {
  constexpr const char *kName = "timing";
  const kms::Timing vic16 = *kms::CtaMode(16);
  kms::Timing other = vic16;
  other.pixel_hz += 999;
  Check(kms::SameMode(vic16, other), kName, "999 Hz apart: the same mode");
  other.pixel_hz = vic16.pixel_hz - 1000;
  Check(!kms::SameMode(vic16, other), kName, "1 kHz apart: another mode");
  other = vic16;
  other.h_front += 2;
  other.h_back -= 2;
  Check(!kms::SameMode(vic16, other), kName, "the same totals with other porches: another mode");
  other = vic16;
  other.vic = 0;
  Check(kms::SameMode(vic16, other), kName, "the VIC doesn't count");

  const kms::Edid edid = kms::ParseEdid(BaseBlock(4, 0, {&kDmt1366x768, &kCta1080p60, nullptr, nullptr}), 1);
  Check(!kms::FitsPixelsPerClock(edid.detailed.at(0), 2), kName, "a 1366 pixel line at two a clock: refused");
  Check(kms::FitsPixelsPerClock(edid.detailed.at(0), 1), kName, "at one a clock: runs");
  Check(kms::FitsPixelsPerClock(edid.detailed.at(1), 2), kName, "1080p60 at two a clock: runs");
  Check(!kms::FitsPixelsPerClock(edid.detailed.at(1), 0), kName, "none a clock: refused");

  Check(kms::CtaVic(vic16) == 16 && kms::CtaVic(*kms::CtaMode(19)) == 19, kName, "known modes keep their VIC");
  other = vic16;
  other.vic = 0;
  other.pixel_hz = 148500000U / 100U * 101U;
  Check(kms::CtaVic(other) == 0, kName, "1 % off the clock: no VIC");
  Check(kms::CtaVic(edid.detailed.at(0)) == 0, kName, "a DMT mode: no VIC");
}

void TestRequestedMode() {
  constexpr const char *kName = "requested";
  constexpr unsigned kAuto = PRVSLY_RESOLUTION_AUTO_LINES;
  kms::Edid edid;
  edid.valid = true;
  edid.vic_count = 3;
  edid.vics.at(0) = 16;
  edid.vics.at(1) = 31;
  edid.vics.at(2) = 4;
  edid.detailed_count = 1;
  edid.detailed.at(0) = kms::ParseEdid(BaseBlock(4, 0, {&kDmt1024x768, nullptr, nullptr, nullptr}), 1).detailed.at(0);
  edid.first_is_preferred = true;

  std::optional<kms::Timing> mode = kms::RequestedMode({.fps = kDisplayHz, .lines = kAuto}, edid);
  Check(mode && IsDmt1024x768(*mode), kName, "Auto: the display's own mode, at its own clock");
  mode = kms::RequestedMode({.fps = kDisplayHz, .lines = PRVSLY_RESOLUTION_1080_LINES}, edid);
  Check(mode && mode->vic == 16, kName, "1080 lines: 1080p60");
  mode = kms::RequestedMode({.fps = kDisplayHz, .lines = PRVSLY_RESOLUTION_720_LINES}, edid);
  Check(mode && mode->vic == 4, kName, "720 lines: 720p60");
  Check(!kms::RequestedMode({.fps = kFiftyHz, .lines = PRVSLY_RESOLUTION_720_LINES}, edid), kName,
        "720 lines at 50 Hz, 720p50 not listed: none");
  mode = kms::RequestedMode({.fps = kDisplayHz, .lines = PRVSLY_RESOLUTION_768_LINES}, edid);
  Check(mode && IsDmt1024x768(*mode), kName, "768 lines: the display's own 1024x768, a detailed timing, at its clock");
  Check(!kms::RequestedMode({.fps = kDisplayHz, .lines = 600}, edid), kName, "600 lines: none");

  kms::Edid wide = edid;
  wide.detailed.at(0) = *kms::CtaMode(16);
  Check(!kms::RequestedMode({.fps = kDisplayHz, .lines = PRVSLY_RESOLUTION_768_LINES}, wide), kName,
        "768 lines on a display without a 1024x768 timing: none, though it lists CTA modes");

  edid.detailed.at(0) = *kms::CtaMode(16);
  mode = kms::RequestedMode({.fps = kFiftyHz, .lines = kAuto}, edid);
  Check(mode && mode->vic == 31 && mode->pixel_hz == kms::CtaMode(31)->pixel_hz, kName,
        "Auto, a preferred CTA mode: the one of its size nearest the frame rate");
  edid.vic_count = 1;
  edid.vics.at(0) = 4;
  mode = kms::RequestedMode({.fps = kFiftyHz, .lines = kAuto}, edid);
  Check(mode && IsVic16(*mode), kName, "Auto, a preferred CTA mode not listed: as the display names it");
  Check(!kms::RequestedMode({.fps = kDisplayHz, .lines = PRVSLY_RESOLUTION_1080_LINES}, edid), kName,
        "1080 lines not listed: none");

  edid.first_is_preferred = false;
  Check(!kms::RequestedMode({.fps = kDisplayHz, .lines = kAuto}, edid), kName, "Auto without a preferred mode: none");

  // Two 1024x768 timings, the 60 Hz one first and one at about 69 Hz.
  constexpr std::uint32_t kFasterClockHz = 75000000;
  const kms::Timing sixty = kms::ParseEdid(BaseBlock(4, 0, {&kDmt1024x768, nullptr, nullptr, nullptr}), 1).detailed.at(0);
  kms::Timing faster = sixty;
  faster.pixel_hz = kFasterClockHz;
  edid.detailed_count = 2;
  edid.detailed.at(0) = sixty;
  edid.detailed.at(1) = faster;
  const kms::Size xga{.width = 1024, .height = PRVSLY_RESOLUTION_768_LINES};
  mode = kms::DetailedMode(xga, kNextHz, edid);
  Check(mode && mode->pixel_hz == kFasterClockHz, kName, "the display's own mode nearest 68 Hz: the faster one");
  mode = kms::DetailedMode(xga, kDisplayHz, edid);
  Check(mode && IsDmt1024x768(*mode), kName, "and nearest 60 Hz: the 60 Hz one");
  Check(!kms::DetailedMode({.width = 1280, .height = PRVSLY_RESOLUTION_768_LINES}, kDisplayHz, edid), kName,
        "1280x768, which the display doesn't list: none");
}

void TestChooseMode() {
  constexpr const char *kName = "mode";
  kms::EdidBytes bytes{};
  constexpr std::array<std::uint8_t, 4> kVics = {16, 31, 4, 19};
  MakeEdid(bytes, kVics, true);
  kms::Edid edid = kms::ParseEdid(bytes, 2);

  const auto choose = [&edid](unsigned vic, double fps) { return kms::ChooseMode(*kms::CtaMode(vic), fps, edid); };
  // True if MODE is VIC's, at VIC's own clock.
  const auto is_mode = [](const std::optional<kms::Timing> &mode, unsigned vic) {
    return mode && mode->vic == vic && mode->pixel_hz == kms::CtaMode(vic)->pixel_hz;
  };
  Check(is_mode(choose(16, kDisplayHz), 16), kName, "60 Hz: 1080p60 at its own clock");
  Check(is_mode(choose(31, kDisplayHz), 16), kName, "60 Hz from 1080p50: 1080p60");
  Check(is_mode(choose(4, kDisplayHz), 4), kName, "60 Hz: 720p60 at its own clock");
  Check(is_mode(choose(19, kDisplayHz), 4), kName, "60 Hz from 720p50: 720p60");
  Check(is_mode(choose(16, kFiftyHz), 31), kName, "50 Hz from 1080p60: 1080p50");
  Check(is_mode(choose(4, kNextHz), 4), kName, "68 Hz: 720p60, the nearest");

  kms::Timing unknown = *kms::CtaMode(16);
  unknown.h_active = 1024;
  unknown.v_active = 768;
  Check(!kms::ChooseMode(unknown, kDisplayHz, edid), kName, "no known mode of 1024x768: none");

  constexpr std::array<std::uint8_t, 2> kOnly50 = {31, 19};
  MakeEdid(bytes, kOnly50, true);
  edid = kms::ParseEdid(bytes, 2);
  Check(!choose(16, kDisplayHz), kName, "refused when the display doesn't list 1080p60");

  const std::optional<kms::Size> full_hd = kms::SizeWithLines(1080);
  const std::optional<kms::Size> hd = kms::SizeWithLines(720);
  const std::optional<kms::Size> xga = kms::SizeWithLines(768);
  Check(full_hd && full_hd->width == 1920 && full_hd->height == 1080 && hd && hd->width == 1280 && xga &&
            xga->width == 1024 && xga->height == 768 && !kms::SizeWithLines(0) && !kms::SizeWithLines(600),
        kName, "1080, 720 and 768 lines are 1920x1080, 1280x720 and 1024x768, others none");
  Check(kms::FindMode({1920, 2640, 1080, 1125}) == kms::CtaMode(31) &&
            kms::FindMode({1280, 1650, 720, 750}) == kms::CtaMode(4) &&
            kms::FindMode({1024, 1344, 768, 806}) == nullptr,
        kName, "known timings recognised, others not");
}

void TestInfoFrame() {
  const kms::AviFrame frame = kms::AviInfoFrame(*kms::CtaMode(31));
  Check(kms::ByteSum(frame) == 0, "avi", "checksum");
  Check(frame.at(0) == 0x82 && frame.at(1) == 2 && frame.at(2) == 13, "avi",
        "header: type 0x82, version 2, 13 bytes");
  Check(frame.at(4) == 0x10 && frame.at(5) == 0x28 && frame.at(6) == 0x04 && frame.at(7) == 31, "avi",
        "RGB, 16:9, limited range, VIC 31");

  const kms::PacketWords words = kms::PacketRamWords(frame);
  Check(words.at(0) == 0x000D0282, "avi", "packet RAM: header in the first word's 3 bytes");
  Check(words.at(1) == (std::uint32_t{frame.at(3)} | 0x10U << 8U | 0x28U << 16U | 0x04U << 24U), "avi",
        "packet RAM: next 4 bytes");
  Check(words.at(2) == 31 && words.at(8) == 0, "avi", "packet RAM: 3 bytes, 4 bytes, ...");
  Check(kms::PacketSlot(kms::kAviInfoFrameType) == 2, "avi", "packet slot 2");

  // A mode without a VIC, as Linux sends it: no picture aspect, the active
  // format the picture's.
  kms::Timing own = *kms::CtaMode(16);
  own.vic = 0;
  const kms::AviFrame plain = kms::AviInfoFrame(own);
  Check(kms::ByteSum(plain) == 0 && plain.at(5) == 0x08 && plain.at(7) == 0, "avi",
        "no VIC: no picture aspect, VIC 0");

  // Circle writes the audio InfoFrame as these two words, the rest 0.
  const kms::AudioFrame audio = kms::AudioInfoFrame();
  const kms::PacketWords audio_words = kms::PacketRamWords(audio);
  Check(kms::ByteSum(audio) == 0, "audio infoframe", "checksum");
  Check(audio_words.at(0) == 0x000A0184 && audio_words.at(1) == 0x00000170, "audio infoframe",
        "type 0x84, version 1, 10 bytes; checksum 0x70, two channels");
  Check(std::ranges::all_of(std::span(audio_words).subspan(2), [](std::uint32_t word) { return word == 0; }),
        "audio infoframe", "the rest refers to the stream");
  Check(kms::PacketSlot(kms::kAudioInfoFrameType) == 4, "audio infoframe", "packet slot 4");
}

void TestAudio() {
  // HDMI's recommended pair for 148.5 MHz at 48 kHz: N 6144, CTS 148500.
  Check(kms::AudioCts({148500000, 6144, 48000}) == 148500, "audio", "CTS 148500 at 148.5 MHz");
  Check(kms::AudioCts({74250000, 6144, 48000}) == 74250, "audio", "CTS 74250 at 74.25 MHz");
  Check(kms::AudioCts({148500000, 6144, 0}) == 0, "audio", "no sample rate, no CTS");
  Check(kms::AudioCts({std::numeric_limits<std::uint64_t>::max(), 6144, 48000}) == 0, "audio",
        "f_TMDS N past 64 bits refused");
  Check(kms::AudioN(48000) == 6144 && kms::AudioN(44100) == 5644, "audio", "N is 128 fs / 1000");
}

}  // namespace

// The mode a port the kernel starts runs first: what the request asks for,
// else the display's preferred mode, else 1080p60, the first the port runs.
void TestStartingMode() {
  constexpr const char *kName = "starting";
  constexpr unsigned kAuto = PRVSLY_RESOLUTION_AUTO_LINES;
  const auto any = [](const kms::Timing &) { return true; };
  kms::Edid edid;
  edid.valid = true;
  edid.vic_count = 2;
  edid.vics.at(0) = 16;
  edid.vics.at(1) = 4;
  edid.detailed_count = 1;
  edid.detailed.at(0) = kms::ParseEdid(BaseBlock(4, 0, {&kDmt1024x768, nullptr, nullptr, nullptr}), 1).detailed.at(0);
  edid.first_is_preferred = true;

  std::optional<kms::Timing> mode = kms::StartingMode({.fps = kDisplayHz, .lines = kAuto}, edid, any);
  Check(mode && IsDmt1024x768(*mode), kName, "Auto: the display's preferred mode");
  mode = kms::StartingMode({.fps = kDisplayHz, .lines = PRVSLY_RESOLUTION_720_LINES}, edid, any);
  Check(mode && mode->vic == 4, kName, "720 lines: 720p60");
  mode = kms::StartingMode({.fps = kFiftyHz, .lines = PRVSLY_RESOLUTION_1080_LINES}, edid, any);
  Check(mode && IsDmt1024x768(*mode), kName, "1080p50 not listed: the preferred mode");
  mode = kms::StartingMode({.fps = kDisplayHz, .lines = kAuto}, edid,
                           [](const kms::Timing &timing) { return timing.vic != 0; });
  Check(mode && mode->vic == 16, kName, "the preferred mode not runnable: 1080p60");

  const kms::Edid none;
  mode = kms::StartingMode({.fps = kDisplayHz, .lines = kAuto}, none, any);
  Check(mode && mode->vic == 16, kName, "no EDID: 1080p60");
  Check(!kms::StartingMode({.fps = kDisplayHz, .lines = kAuto}, none, [](const kms::Timing &) { return false; }),
        kName, "nothing runnable: none");
}

int main() {
  TestChecksum();
  TestEdid();
  TestDetailedTimings();
  TestReadEdid();
  TestCtaLimits();
  TestTimings();
  TestChooseMode();
  TestRequestedMode();
  TestStartingMode();
  TestInfoFrame();
  TestAudio();
  return prvsly::test::Finish();
}
