/**
 * @file hvs_channel.cpp
 * @brief Showing lists on the channel taken over: see `hvs_channel.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/display/hvs_channel.hpp"

#include "core/bits/bits.hpp"
#include "boards/raspberry-pi/display/clock.hpp"
#include "boards/raspberry-pi/display/mmio.hpp"

#include <array>
#include <circle/synchronize.h>

namespace kms {

Mmio HvsChannel::ListWord(unsigned index) const { return m_Base + (hvs::DlistOffset + kWordBytes * index); }

void HvsChannel::TakeOver(const FoundChannel &found) {
  m_nPort = found.port;
  m_nChannel = found.channel;
  m_Size = found.size;
  // A port refused earlier in the same `Attach()` and taken now refused nothing.
  m_Refusals.ports.at(found.port) = Refusal::kNone;
}

void HvsChannel::UseRegion(const ListRegion &region, std::optional<std::uint32_t> firmware_list) {
  m_Region = region;
  m_Region.UploadKernels([this](unsigned index, std::uint32_t word) { Write(ListWord(index), word); });
  m_FirmwareList = firmware_list;
  m_bAttached = true;
}

void HvsChannel::ShowList(std::span<const std::uint32_t> words) {
  const unsigned slot =
      m_Region.WriteList(words, [this](unsigned index, std::uint32_t word) { Write(ListWord(index), word); });
  // The list is in memory before the channel is pointed at it.
  DataSyncBarrier();
  PointChannelAt(slot);
}

void HvsChannel::ShowBackground() {
  if (m_bAttached) {
    const std::array<std::uint32_t, 1> end = {hvs::CtlEnd};
    ShowList(end);
  }
}

bool HvsChannel::WaitForChange(unsigned from, std::chrono::milliseconds timeout) const {
  return WaitUntil([&] { return FrameCount() != from; }, timeout);
}

void HvsChannel::Restore() {
  if (!m_bAttached) {
    return;
  }
  if (m_FirmwareList) {
    PointChannelAt(*m_FirmwareList);
  } else {
    ShowBackground();
  }
}

}  // namespace kms
