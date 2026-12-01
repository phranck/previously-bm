/**
 * @file hvs_output.cpp
 * @brief The BCM2712's HVS: see `hvs_output.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/display/pi5/hvs_output.hpp"

#include "boards/raspberry-pi/display/clock.hpp"
#include "boards/raspberry-pi/display/hdmi.hpp"
#include "boards/raspberry-pi/display/mmio.hpp"
#include "boards/raspberry-pi/display/pixel_valve.hpp"
#include "boards/raspberry-pi/display/port_choice.hpp"

#include <algorithm>
#include <array>
#include <span>

namespace kms {

namespace {

/// How long a channel's frame count is watched to see that it runs: 100 ms,
/// holding the core; a count that doesn't move in that time is a channel
/// that doesn't run.
constexpr std::chrono::milliseconds kRunCheck{100};
/// Pixel valve 1's channel: `1`, which feeds it only if `CONTROL`'s
/// `ControlDsp1` says so.
constexpr unsigned kChannelOfPv1 = 1;

}  // namespace

Hvs::Hvs()
    : HvsChannel(FromBus(hvs::Bus)), m_ListAreas(hvs::DlistWords), m_UpmAreas(hvs::UpmUnits),
      m_LbmAreas(hvs::LbmBlocks) {}

Hvs::~Hvs() {
  if (m_pOther != nullptr) {
    m_pOther->m_pOther = nullptr;
  }
}

void Hvs::Pair(Hvs &other) {
  if (&other == this) {
    return;
  }
  if (m_pOther != nullptr) {
    m_pOther->m_pOther = nullptr;
  }
  if (other.m_pOther != nullptr) {
    other.m_pOther->m_pOther = nullptr;
  }
  m_pOther = &other;
  other.m_pOther = this;
}

Mmio Hvs::ChannelBase(unsigned channel) const { return Base() + (Layout().first + Layout().stride * channel); }

bool Hvs::ChannelRunning(unsigned channel) const {
  // Enabled and composing frames: the frame count moves.
  const Mmio base = ChannelBase(channel);
  if ((Read(base + hvs::Ctrl0) & hvs::CtrlEnable) == 0) {
    return false;
  }
  const Mmio status = base + Layout().status;
  if (Get(hvs::StatMode, Read(status)) == hvs::ModeDisabled) {
    return false;
  }
  const unsigned from = Get(hvs::StatFrame, Read(status));
  return WaitUntil([&] { return Get(hvs::StatFrame, Read(status)) != from; }, kRunCheck);
}

bool Hvs::FindChannel(unsigned port) {
  const kms::Port &wiring = Ports.at(port);
  if (!PixelValveRunning(wiring.wiring.pv)) {
    return false;
  }
  if (wiring.channel == kChannelOfPv1 && Get(hvs::ControlDsp1, Read(Base() + hvs::Control)) != 0) {
    return false;
  }
  if (!ChannelRunning(wiring.channel)) {
    return false;
  }
  const std::uint32_t ctrl = Read(ChannelBase(wiring.channel) + hvs::Ctrl0);
  TakeOver({.port = port,
            .channel = wiring.channel,
            .size = {.width = Get(hvs::CtrlWidth, ctrl) + 1, .height = Get(hvs::CtrlHeight, ctrl) + 1}});
  return true;
}

void Hvs::NoteFirmwareList(unsigned channel) {
  const unsigned start = Get(hvs::List, Read(ChannelBase(channel) + Layout().dl));
  unsigned word = start;
  bool first = true;
  while (word < hvs::DlistWords) {
    std::array<std::uint32_t, kMaxEntryWords> entry{};
    const unsigned available = std::min<unsigned>(hvs::DlistWords - word, entry.size());
    for (unsigned index = 0; index < available; index++) {
      entry.at(index) = Read(ListWord(word + index));
    }
    const std::optional<EntryUse> use = ReadEntry(std::span(entry).first(available));
    if (!use) {
      break;
    }
    if (use->has_upm) {
      m_nUpmHandlesUsed |= Bit(use->upm_handle);
      m_UpmAreas.Add({.base = use->upm_base, .size = use->upm_units});
    }
    if (use->has_lbm) {
      m_LbmAreas.Add({.base = use->lbm, .size = use->lbm_blocks});
    }
    if (first && channel == Channel()) {
      m_nFirmwareAddress = use->address;
      m_nFirmwarePitch = use->pitch;
    }
    first = false;
    word += use->words;
  }
  // The list's words, with its end word.
  m_ListAreas.Add({.base = start, .size = word + 1 - start});
}

bool Hvs::ReadStepping() {
  const std::uint32_t version = Get(hvs::VersionNumber, Read(Base() + hvs::Version));
  if (version != hvs::VersionC && version != hvs::VersionD) {
    return false;
  }
  m_bD = version == hvs::VersionD;
  return (Read(Base() + hvs::Control) & hvs::ControlEnable) != 0;
}

bool Hvs::Attach(std::optional<unsigned> only) {
  if (!ReadStepping()) {
    return false;
  }
  // The firmware may run the other port without a display.
  const bool found = TakePort(only, PluggedPorts(Ports), [this](unsigned port) { return FindChannel(port); });
  if (!found) {
    return false;
  }
  return ClaimMemory(Get(hvs::List, Read(ChannelBase(Channel()) + Layout().dl)));
}

bool Hvs::AttachCold(unsigned port) {
  if (!ReadStepping()) {
    return false;
  }
  const kms::Port &wiring = Ports.at(port);
  if (wiring.channel == kChannelOfPv1 && Get(hvs::ControlDsp1, Read(Base() + hvs::Control)) != 0) {
    return false;
  }
  TakeOver({.port = port, .channel = wiring.channel, .size = {}});
  return ClaimMemory(std::nullopt);
}

bool Hvs::ClaimMemory(std::optional<std::uint32_t> firmware_list) {
  // The memory used by the firmware's lists on every running channel.
  m_ListAreas.Clear();
  m_UpmAreas.Clear();
  m_LbmAreas.Clear();
  m_nUpmHandlesUsed = 0;
  m_nFirmwareAddress = 0;
  m_nFirmwarePitch = 0;
  for (unsigned channel = 0; channel < hvs::ChannelCount; channel++) {
    if ((Read(ChannelBase(channel) + hvs::Ctrl0) & hvs::CtrlEnable) != 0) {
      NoteFirmwareList(channel);
    }
  }
  // The paired output's region and handle, while it has them.
  const bool paired = m_pOther != nullptr && m_pOther->Attached();
  const std::array<Area, 1> other_region = {
      {{.base = paired ? m_pOther->Region().SmoothKernel() : 0, .size = paired ? ListRegion::kWords : 0}}};
  const std::optional<unsigned> base = m_ListAreas.FirstClear(ListRegion::kBases, ListRegion::kWords, other_region);
  if (!base) {
    return false;
  }
  static_assert(hvs::UpmHandles == kHandleMaskHandles, "one bit of the mask for each prefetch handle");
  const std::optional<unsigned> handle =
      HighestFreeHandle(m_nUpmHandlesUsed | (paired ? Bit(m_pOther->m_nUpmHandle) : 0U));
  if (!handle) {
    return false;
  }
  m_nUpmHandle = *handle;
  m_PlaneUpm = {};
  m_PlaneLbm = {};
  UseRegion(ListRegion(*base), firmware_list);
  SetBits(ChannelBase(Channel()) + hvs::Ctrl1, hvs::Ctrl1BackgroundFill);
  return true;
}

bool Hvs::Show(const Plane &plane) {
  if (!Attached()) {
    return false;
  }
  // The paired output's plane, while it shows one.
  const bool paired = m_pOther != nullptr && m_pOther->Attached();
  const std::array<Area, 1> other_upm = {paired ? m_pOther->m_PlaneUpm : Area{}};
  const std::array<Area, 1> other_lbm = {paired ? m_pOther->m_PlaneLbm : Area{}};
  const unsigned upm_units = UpmUnitsFor(plane.pitch);
  const std::optional<unsigned> upm = m_UpmAreas.FindFree(upm_units, other_upm);
  if (!upm) {
    return false;
  }
  PlaneMemory memory{.upm_handle = m_nUpmHandle,
                     .upm_base = *upm,
                     .scaling = {.lbm = 0, .kernel = Region().Kernel(plane.nearest)}};
  const unsigned lbm = LbmBlocksFor(plane);
  if (lbm != 0) {
    const std::optional<unsigned> blocks = m_LbmAreas.FindFree(lbm, other_lbm);
    if (!blocks) {
      return false;
    }
    memory.scaling.lbm = *blocks;
  }
  const std::optional<DisplayList> list = BuildList(plane, memory, m_bD);
  if (!list) {
    return false;
  }
  ShowList(std::span(list->words).first(list->count));
  m_PlaneUpm = {.base = *upm, .size = upm_units};
  m_PlaneLbm = {.base = memory.scaling.lbm, .size = lbm};
  return true;
}

unsigned Hvs::FrameCount() const {
  return Get(hvs::StatFrame, Read(ChannelBase(Channel()) + Layout().status));
}

void Hvs::PointChannelAt(unsigned start) { Write(ChannelBase(Channel()) + Layout().lptrs, Put(hvs::List, start)); }

void Hvs::StopChannel() {
  const Mmio ctrl0 = ChannelBase(Channel()) + hvs::Ctrl0;
  const std::uint32_t ctrl = Read(ctrl0);
  if ((ctrl & hvs::CtrlEnable) == 0) {
    return;
  }
  Write(ctrl0, ctrl | hvs::CtrlReset);
  Write(ctrl0, (ctrl | hvs::CtrlReset) & ~hvs::CtrlEnable);
}

void Hvs::StartChannel(const Size &size) {
  const Mmio base = ChannelBase(Channel());
  Write(base + hvs::Ctrl0, hvs::CtrlReset);
  Write(base + hvs::Ctrl1, (Read(base + hvs::Ctrl1) & ~hvs::Ctrl1Interlace) | hvs::Ctrl1BackgroundFill);
  Write(base + hvs::Ctrl0, hvs::CtrlEnable | Put(hvs::CtrlWidth, size.width - 1) |
                               Put(hvs::CtrlHeight, size.height - 1));
  SetSize(size);
}

}  // namespace kms
