/**
 * @file hvs_output.cpp
 * @brief The BCM2711's HVS: see `hvs_output.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/display/pi4/hvs_output.hpp"

#include "boards/raspberry-pi/display/mmio.hpp"
#include "boards/raspberry-pi/display/pixel_valve.hpp"

#include <algorithm>

namespace kms {

namespace {

/// The one plane's line buffer memory starts here: word `32768`, leaving
/// the `28672` words up to `hvs::LbmWords`. The entry names it for vertical
/// scaling, and `Hvs::Show()` refuses a plane that would run past the end.
constexpr unsigned kLbmBase = 32768;

}  // namespace

bool Hvs::FindChannel(unsigned port) {
  // The port's pixel valve must be running too: a mux field the firmware
  // never set says nothing.
  const kms::Port &wiring = Ports.at(port);
  if (!PixelValveRunning(wiring.wiring.pv)) {
    return false;
  }
  const std::uint32_t mux = Get(hvs::OutputMux, Read(Register(wiring.hvs_mux)));
  if (mux == hvs::MuxNone) {
    return false;
  }
  const std::uint32_t ctrl = Read(Register(hvs::Of(hvs::DispCtrlX, mux)));
  const std::uint32_t mode = Get(hvs::StatMode, Read(Register(hvs::Of(hvs::DispStatX, mux))));
  if ((ctrl & hvs::CtrlEnable) == 0 || mode != hvs::ModeRun) {
    return false;
  }
  const Size size = {.width = Get(hvs::CtrlWidth, ctrl), .height = Get(hvs::CtrlHeight, ctrl)};
  if (size.width == 0 || size.height == 0) {
    return false;
  }
  TakeOver({.port = port, .channel = mux, .size = size});
  return true;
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
  if ((Read(Register(hvs::DispCtrl)) & hvs::DispCtrlEnable) == 0) {
    return false;
  }
  // The port asked for; else the port the firmware shows its picture on,
  // HDMI0 if both.
  bool found = false;
  if (only) {
    found = *only < Ports.size() && FindChannel(*only);
  }
  for (unsigned port = 0; port < Ports.size() && !found && !only; port++) {
    found = FindChannel(port);
  }
  if (!found) {
    return false;
  }
  const std::uint32_t firmware_list = Read(Register(hvs::Of(hvs::DispList, Channel())));
  if (firmware_list >= hvs::DlistWords) {
    return false;
  }
  const unsigned firmware_end = FirmwareListEnd(firmware_list);
  const auto *base = std::ranges::find_if(ListRegion::kBases, [&](unsigned candidate) {
    return candidate + ListRegion::kWords <= firmware_list || candidate > firmware_end;
  });
  if (base == ListRegion::kBases.end()) {
    return false;
  }
  UseRegion(ListRegion(*base), firmware_list);
  SetBits(Register(hvs::Of(hvs::DispBkgndX, Channel())), hvs::BkgndFill);
  return true;
}

bool Hvs::Show(const Plane &plane) {
  if (!Attached() || kLbmBase + LbmWords(plane) > hvs::LbmWords) {
    return false;
  }
  const std::optional<DisplayList> list =
      BuildList(plane, {.lbm = kLbmBase, .kernel = Region().Kernel(plane.nearest)});
  if (!list) {
    return false;
  }
  ShowList(std::span(list->words).first(list->count));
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
