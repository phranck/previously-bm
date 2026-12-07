/**
 * @file hvs_output.cpp
 * @brief The BCM2711's HVS: see `hvs_output.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/display/pi4/hvs_output.hpp"

#include "boards/raspberry-pi/display/hdmi.hpp"
#include "boards/raspberry-pi/display/pi4/channel_check.hpp"
#include "boards/raspberry-pi/display/mmio.hpp"
#include "boards/raspberry-pi/display/pixel_valve.hpp"
#include "boards/raspberry-pi/display/port_choice.hpp"

#include <optional>
#include <span>

namespace kms {

static_assert(Ports.size() == kHdmiPorts, "a refusal noted for each of the board's ports");

bool Hvs::FindChannel(unsigned port) {
  // The port's pixel valve must be running too: a mux field the firmware
  // never set says nothing.
  const kms::Port &wiring = Ports.at(port);
  if (!PixelValveRunning(wiring.wiring.pv)) {
    return RefusePort(port, Refusal::kPixelValveStopped);
  }
  const std::uint32_t mux = Get(hvs::OutputMux, Read(Register(wiring.hvs_mux)));
  if (mux == hvs::MuxNone) {
    return RefusePort(port, Refusal::kNoChannel);
  }
  const std::uint32_t ctrl = Read(Register(hvs::Of(hvs::DispCtrlX, mux)));
  const Refusal refusal = ChannelRefusal(ctrl, Read(Register(hvs::Of(hvs::DispStatX, mux))));
  if (refusal != Refusal::kNone) {
    return RefusePort(port, refusal);
  }
  TakeOver({.port = port,
            .channel = mux,
            .size = {.width = Get(hvs::CtrlWidth, ctrl), .height = Get(hvs::CtrlHeight, ctrl)}});
  return true;
}

MemoryAreas Hvs::ListsInUse() const {
  MemoryAreas lists(hvs::DlistWords);
  for (unsigned channel = 0; channel < hvs::ChannelCount; channel++) {
    if ((Read(Register(hvs::Of(hvs::DispCtrlX, channel))) & hvs::CtrlEnable) == 0) {
      continue;
    }
    const std::uint32_t start = Read(Register(hvs::Of(hvs::DispList, channel)));
    if (start < hvs::DlistWords) {
      // The list's words, with its end word.
      lists.Add({.base = start, .size = FirmwareListEnd(start) + 1 - start});
    }
  }
  return lists;
}

unsigned Hvs::FirmwareListEnd(unsigned start) const {
  // Entries until the end word.
  unsigned end = start;
  while (end < hvs::DlistWords) {
    const std::uint32_t word = Read(ListWord(end));
    const unsigned size = Get(hvs::CtlSize, word);
    if ((word & hvs::CtlEnd) != 0 || size == 0) {
      break;
    }
    end += size;
  }
  return end;
}

bool Hvs::Attach(std::optional<unsigned> only) {
  ClearRefusals();
  if ((Read(Register(hvs::DispCtrl)) & hvs::DispCtrlEnable) == 0) {
    return Refuse(Refusal::kHvsStopped);
  }
  if (!TakePort(only, PluggedPorts(Ports), [this](unsigned port) { return FindChannel(port); })) {
    return false;
  }
  const std::uint32_t firmware_list = Read(Register(hvs::Of(hvs::DispList, Channel())));
  if (firmware_list >= hvs::DlistWords) {
    return Refuse(Refusal::kListOutside);
  }
  const std::optional<unsigned> base = ListRegion::FindBase(ListsInUse(), PairedRegion());
  if (!base) {
    return Refuse(Refusal::kNoListRoom);
  }
  m_PlaneLbm = {};
  UseRegion(ListRegion(*base), firmware_list);
  SetBits(Register(hvs::Of(hvs::DispBkgndX, Channel())), hvs::BkgndFill);
  return true;
}

bool Hvs::Show(const Plane &plane) {
  if (!Attached()) {
    return false;
  }
  const unsigned words = LbmWords(plane);
  unsigned lbm = 0;
  if (words != 0) {
    // Clear of the paired output's plane, while it shows one.
    const Hvs *other = Paired();
    const std::optional<unsigned> base = PlaneLbmBase(words, other != nullptr ? other->m_PlaneLbm : Area{});
    if (!base) {
      return false;
    }
    lbm = *base;
  }
  const std::optional<DisplayList> list = BuildList(plane, {.lbm = lbm, .kernel = Region().Kernel(plane.nearest)});
  if (!list) {
    return false;
  }
  ShowList(std::span(list->words).first(list->count));
  m_PlaneLbm = {.base = lbm, .size = words};
  return true;
}

unsigned Hvs::FrameCount() const {
  const hvs::FrameCounter &counter = hvs::FrameCounters.at(Channel());
  return Get(counter.field, Read(Register(counter.reg)));
}

void Hvs::PointChannelAt(unsigned start) { Write(Register(hvs::Of(hvs::DispList, Channel())), start); }

void Hvs::StopChannel() {
  const Mmio ctrl = Register(hvs::Of(hvs::DispCtrlX, Channel()));
  if ((Read(ctrl) & hvs::CtrlEnable) == 0) {
    return;
  }
  Write(ctrl, hvs::CtrlReset);
  Write(ctrl, 0);
}

void Hvs::StartChannel(const Size &size) {
  const Mmio ctrl = Register(hvs::Of(hvs::DispCtrlX, Channel()));
  Write(ctrl, 0);
  Write(ctrl, hvs::CtrlReset);
  Write(ctrl, 0);
  Write(ctrl, hvs::CtrlEnable | Put(hvs::CtrlWidth, size.width) | Put(hvs::CtrlHeight, size.height));
  const Mmio background = Register(hvs::Of(hvs::DispBkgndX, Channel()));
  const std::uint32_t kept = Read(background) & ~(hvs::BkgndBackToBack | hvs::BkgndGamma | hvs::BkgndInterlace);
  Write(background, kept | hvs::BkgndFill);
  SetSize(size);
}

}  // namespace kms
