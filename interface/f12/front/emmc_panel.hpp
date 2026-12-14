/**
 * @file emmc_panel.hpp
 * @brief Derive the preview and the confirmation from the same validated plan.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */
#ifndef PRVSLY_INTERFACE_F12_FRONT_EMMC_PANEL_HPP_
#define PRVSLY_INTERFACE_F12_FRONT_EMMC_PANEL_HPP_
#include "core/storage/emmc_runtime.hpp"
#include "core/text/text_line.hpp"
#include "emulator/previous/machine/next_settings.hpp"
#include "interface/f12/menu_picture.hpp"

#include <algorithm>
#include <bit>

namespace prvsly::f12 {
/// MiB as shown by the Kit, with thousands separated by commas.
/// @param n A capacity in whole MiB.
/// @return Formatted capacity.
inline TextLine MiB(unsigned n) {
  TextLine text;
  constexpr unsigned thousands = 1000, hundreds = 100, tens = 10;
  if (n >= thousands) {
    text << n / thousands << ',';
    n %= thousands;
    if (n < hundreds) {
      text << '0';
    }
    if (n < tens) {
      text << '0';
    }
  }
  text << n << " MiB";
  return text;
}
/// One frame's preview, retained until the frame is drawn.
struct EmmcPreview {
  TextLine capacity; ///< Device capacity.
  TextLine start; ///< Space through the end of the start partition.
  TextLine free; ///< Remaining whole MiB.
  TextLine ids; ///< Selected targets.
  TextLine used; ///< Size of the new partition.
  TextLine left; ///< Remaining capacity after creation.
  TextLine note; ///< Availability or recovery guidance.
  std::optional<emmc::Plan> plan; ///< Exact layout behind the displayed readings.
  /// Compute all controls and readings for a fresh frame.
  /// @param v Current choices and confirmation text.
  /// @param drives Pending drive configuration.
  /// @param texts Borrowed readings for this frame.
  void Show(MenuValues &v, const machine::Drives &drives, MenuTexts &texts) {
    const auto &l = emmc::medium.layout;
    const auto &p = l.plan;
    const auto state = l.state;
    const bool ready = state == emmc::State::Ready;
    const bool interrupted = state == emmc::State::Interrupted;
    unsigned occupied = 0;
    for (unsigned i = 0; i < next::kScsiTargets; ++i) {
      const auto &drive = drives.at(i);
      if (drive.inserted || drive.device != next::ScsiDevice::None) {
        occupied |= 1U << i;
      }
    }
    const unsigned available = (p.capacity - p.start) / emmc::unit - (ready ? p.Partition().length / emmc::unit : 0);
    capacity = MiB(p.capacity / emmc::unit);
    start = MiB(p.start / emmc::unit);
    free = MiB(available);
    v.SetOn(Setting::EmmcMode, state == emmc::State::Available || interrupted);
    // An interrupted plan keeps its original sizes, count and IDs.
    v.SetOn(Setting::EmmcIds, interrupted);
    if (interrupted) {
      const auto disks = std::popcount(p.targets);
      v.SetChoice(Setting::EmmcMode, std::min(2, disks));
      v.SetChoice(Setting::EmmcCount, std::max(0, disks - 2));
      if (p.disk) {
        v.SetChoice(Setting::EmmcSize, static_cast<int>(std::ranges::find(emmc::sizes, p.disk) - emmc::sizes.begin()));
      }
    }
    const int mode = v.Choice(Setting::EmmcMode);
    const unsigned size = mode ? emmc::sizes.at(static_cast<unsigned>(v.Choice(Setting::EmmcSize))) : 0;
    const unsigned max_count =
        size ? std::min(static_cast<unsigned>(7 - std::popcount(occupied)), (available ? available - 1 : 0) / size) : 0;
    const int rows = std::max(1, static_cast<int>(max_count) - 1);
    v.SetRows(Setting::EmmcCount, interrupted ? v.Choice(Setting::EmmcCount) + 1 : rows);
    if (!interrupted && mode == 2) {
      v.SetChoice(Setting::EmmcCount, std::min(v.Choice(Setting::EmmcCount), rows - 1));
    }
    const auto count = mode == 2 ? static_cast<unsigned>(2 + v.Choice(Setting::EmmcCount)) : static_cast<unsigned>(mode);
    plan = l.Offer(occupied, size, count);
    if (ready) {
      if (p.targets) {
        note << "Native disks are allocated. Existing SCSI devices take "
                "priority at startup.";
      } else {
        note << (emmc::medium.images ? "Open eMMC: in Disks to use images. New "
                                       "blank disks are saved there."
                                     : "The eMMC image volume could not be "
                                       "mounted. No data was replaced.");
      }
    } else if (state == emmc::State::Unsafe) {
      note << "The partition layout could not be verified. No changes are "
              "available.";
    } else if (interrupted && !plan) {
      note << "An original SCSI target is occupied. No changes are available.";
    } else if (interrupted) {
      note << "Creation was interrupted. Confirm the original layout to resume "
              "after shutdown.";
    } else if (!plan && state != emmc::State::Full) {
      note << "There is not enough unallocated space or there are too few free "
              "SCSI targets for this choice.";
    }
    v.SetOn(Setting::EmmcUsed, plan.has_value());
    if (plan) {
      for (unsigned i = 0; i < next::kScsiTargets; ++i) {
        if (plan->targets & (1U << i)) {
          if (!ids.View().empty()) {
            ids << ", ";
          }
          ids << i;
        }
      }
      const auto allocated = plan->Partition().length / emmc::unit;
      used = MiB(allocated);
      left = MiB(available - allocated);
      TextLine subtitle, description;
      if (size) {
        subtitle << "SCSI disks " << ids.View();
      } else {
        subtitle << "Disk Images (FAT32)";
      }
      description << "Previously will use " << used.View() << " of unallocated space on the eMMC.";
      if (size) {
        description << " Each disk will hold " << MiB(size).View() << '.';
      }
      static_cast<void>(v.SetText(Setting::EmmcIds, subtitle.View()));
      static_cast<void>(v.SetText(Setting::EmmcUsed, description.View()));
    }
    auto show = [&](Setting s, const TextLine &text) {
      texts.readings.at(static_cast<std::size_t>(s)) = text.View().empty() || state == emmc::State::Unsafe ? "-" : text.View();
    };
    show(Setting::EmmcCapacity, capacity);
    show(Setting::EmmcStart, start);
    show(Setting::EmmcFree, free);
    show(Setting::EmmcIds, ids);
    show(Setting::EmmcUsed, used);
    show(Setting::EmmcLeft, left);
    texts.notes.at(static_cast<std::size_t>(Setting::EmmcMode)) = note.View();
  }
};
} // namespace prvsly::f12
#endif
