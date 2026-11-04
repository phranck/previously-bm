/**
 * @file firmware.cpp
 * @brief Asking the firmware: see `firmware.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/display/firmware.hpp"

#include "boards/raspberry-pi/display/log_source.hpp"
#include "boards/raspberry-pi/log/log.hpp"

#include <algorithm>
#include <array>
#include <circle/bcmpropertytags.h>
#include <circle/macros.h>
#include <span>

namespace kms {

namespace {

/// The firmware's "get EDID block for display" tag: `0x00030023`, which
/// takes a display ID; the older `PROPTAG_GET_EDID_BLOCK` asks for the
/// default display only.
constexpr std::uint32_t kGetEdidBlockForDisplay = 0x00030023;

/// One block of an EDID: `kEdidBlockBytes`, `128`, bytes.
using EdidBlock = std::array<std::uint8_t, kEdidBlockBytes>;

/** @brief The firmware's "get EDID block for display" request and answer. */
struct EdidBlockForDisplay {
  TPropertyTag tag;              ///< The tag's header.
  std::uint32_t block_number;    ///< The block asked for, `0` for the base block.
  std::uint32_t display_id;      ///< The display asked about.
  EdidBlock block;               ///< The block, in the answer.
} PACKED;

/**
 * @brief Reads one block of a display's EDID.
 * @param display_id The firmware's display ID; the older tag leaves it
 *        aside.
 * @param default_display `true` to ask with the older tag, for the default
 *        display, rather than the one for a given display.
 * @param block_number The block's number, `0` to `3`.
 * @param block Where the block goes; untouched without one.
 * @return `false` if the firmware gives no block, `true` once it is copied.
 */
bool ReadEdidBlock(std::uint32_t display_id, bool default_display, std::uint32_t block_number,
                   std::span<std::uint8_t, kEdidBlockBytes> block) {
  CBcmPropertyTags tags;
  if (!default_display) {
    EdidBlockForDisplay request{};
    request.block_number = block_number;
    request.display_id = display_id;
    if (!tags.GetTag(kGetEdidBlockForDisplay, &request, sizeof request,
                     sizeof request.block_number + sizeof request.display_id)) {
      return false;
    }
    std::ranges::copy(request.block, block.begin());
    return true;
  }
  TPropertyTagEDIDBlock request{};
  request.nBlockNumber = block_number;
  if (!tags.GetTag(PROPTAG_GET_EDID_BLOCK, &request, sizeof request, sizeof request.nBlockNumber) ||
      request.nStatus != EDID_STATUS_SUCCESS) {
    return false;
  }
  std::ranges::copy(request.Block, block.begin());
  return true;
}

/**
 * @brief Reads a display's EDID with one of the firmware's tags.
 * @param display_id The firmware's display ID.
 * @param default_display `true` to ask with the older tag, for the default
 *        display.
 * @return The base block, then as many extensions as it announces and the
 *         firmware gives, up to three (`kEdidBlocksMax` blocks in all), and
 *         what they say.
 */
DisplayEdid ReadBlocks(std::uint32_t display_id, bool default_display) {
  DisplayEdid read;
  const std::span<std::uint8_t> bytes{read.bytes};
  for (std::size_t block = 0; block < kEdidBlocksMax; block++) {
    if (block != 0 && block > read.bytes.at(kEdidExtensionsByte)) {
      break;
    }
    const std::span<std::uint8_t, kEdidBlockBytes> target =
        bytes.subspan(block * kEdidBlockBytes).first<kEdidBlockBytes>();
    if (!ReadEdidBlock(display_id, default_display, static_cast<std::uint32_t>(block), target)) {
      break;
    }
    read.blocks = block + 1;
  }
  read.edid = ParseEdid(read.bytes, read.blocks);
  return read;
}

/**
 * @brief What kind of sink an EDID describes, for the log.
 * @param edid The EDID.
 * @return `"HDMI"`, `"DVI"` or `"not valid"`.
 */
const char *SinkName(const Edid &edid) {
  if (!edid.valid) {
    return "not valid";
  }
  return edid.hdmi ? "HDMI" : "DVI";
}

}  // namespace

DisplayEdid ReadDisplayEdid(const EdidSource &source) {
  DisplayEdid read = ReadBlocks(source.display_id, false);
  if (!read.edid.valid && source.default_display_too) {
    read = ReadBlocks(source.display_id, true);
  }
  prvsly::LogLine(kLogSource, LogNotice) << "EDID (HDMI" << source.port << "): " << read.blocks
                                         << " block(s), " << SinkName(read.edid) << ", "
                                         << read.edid.vic_count << " video modes, "
                                         << read.edid.detailed_count << " detailed timing(s)";
  bool first = true;
  for (const Timing &timing : read.edid.DetailedModes()) {
    prvsly::LogLine(kLogSource, LogNotice) << "EDID timing " << ModeText(timing).View()
                                           << (first && read.edid.first_is_preferred ? ", preferred" : "");
    first = false;
  }
  return read;
}

std::uint32_t ClockRate(std::uint32_t clock_id) {
  CBcmPropertyTags tags;
  TPropertyTagClockRate request{};
  request.nClockId = clock_id;
  if (!tags.GetTag(PROPTAG_GET_CLOCK_RATE, &request, sizeof request, sizeof request.nClockId)) {
    return 0;
  }
  return request.nRate;
}

bool SetClockRate(const ClockSetting &setting) {
  CBcmPropertyTags tags;
  TPropertyTagSetClockRate request{};
  request.nClockId = setting.clock_id;
  request.nRate = setting.hz;
  request.nSkipSettingTurbo = SKIP_SETTING_TURBO;
  return tags.GetTag(PROPTAG_SET_CLOCK_RATE, &request, sizeof request,
                     sizeof request - sizeof request.Tag) != 0;
}

}  // namespace kms
