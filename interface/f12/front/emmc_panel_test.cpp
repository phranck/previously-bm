/**
 * @file emmc_panel_test.cpp
 * @brief Compare Cockpit readings and confirmation with the actual planned extents.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */
#include "interface/f12/front/emmc_panel.hpp"
#include "core/testing/check.hpp"

int main() {
  using namespace prvsly;
  using namespace prvsly::f12;
  using test::Check;
  constexpr auto name = "eMMC preview";
  MenuValues values;
  MenuTexts texts;
  machine::Drives drives{};
  drives.at(0).inserted = true;
  drives.at(5).device = next::ScsiDevice::CdRom;
  auto &layout = emmc::medium.layout;
  layout = {emmc::State::Available, {29824 * emmc::unit, 3584 * emmc::unit}};
  values.SetChoice(Setting::EmmcSize, 2);
  values.SetChoice(Setting::EmmcCount, 2);
  EmmcPreview images;
  images.Show(values, drives, texts);
  Check(images.plan && !images.plan->targets && images.used.View() == "26,240 MiB" && images.left.View() == "0 MiB",
        name, "FAT32 uses the aligned tail");
  values.SetChoice(Setting::EmmcMode, 1);
  EmmcPreview single;
  single.Show(values, drives, texts);
  Check(single.plan && single.ids.View() == "1" && single.used.View() == "2,048 MiB", name, "one disk and its metadata");
  values.SetChoice(Setting::EmmcMode, 2);
  EmmcPreview multiple;
  multiple.Show(values, drives, texts);
  Check(multiple.plan && multiple.plan->targets == 30 && multiple.used.View() == "8,189 MiB" && multiple.left.View() == "18,051 MiB" &&
            values.Rows(Setting::EmmcCount) == 4 && values.Text(Setting::EmmcIds) == "SCSI disks 1, 2, 3, 4" &&
            values.Text(Setting::EmmcUsed).ends_with("Each disk will hold 2,047 MiB."),
        name, "confirmed sizes and IDs agree with the preview, including an empty CD drive");
  layout = {emmc::State::Interrupted, multiple.plan.value()};
  drives.at(2).inserted = true;
  EmmcPreview blocked;
  blocked.Show(values, drives, texts);
  Check(!blocked.plan && !values.On(Setting::EmmcUsed) && values.On(Setting::EmmcIds), name, "a conflict blocks recovery");
  drives.at(2).inserted = false;
  EmmcPreview retry;
  retry.Show(values, drives, texts);
  Check(retry.plan == multiple.plan && !retry.note.View().empty(), name, "explicit recovery offers exactly the original plan");
  layout.state = emmc::State::Ready;
  EmmcPreview ready;
  ready.Show(values, drives, texts);
  Check(!ready.plan && ready.free.View() == "18,051 MiB", name, "published disks cannot be replaced");
  layout.plan = images.plan.value();
  EmmcPreview mountFailed;
  mountFailed.Show(values, drives, texts);
  Check(!mountFailed.plan && mountFailed.note.View().find("could not") != std::string_view::npos, name, "failed mount is reported");
  emmc::medium.images = true;
  EmmcPreview mounted;
  mounted.Show(values, drives, texts);
  Check(!mounted.plan && mounted.note.View().starts_with("Open eMMC:"), name, "the image folder is named after mounting");
  layout = {};
  EmmcPreview unsafe;
  unsafe.Show(values, drives, texts);
  Check(!unsafe.plan && !unsafe.note.View().empty(), name, "unverified media are refused");
  layout = {emmc::State::Available, {4096 * emmc::unit, 3584 * emmc::unit}};
  EmmcPreview small;
  small.Show(values, drives, texts);
  Check(!small.plan && !small.note.View().empty(), name, "insufficient space is reported");
  layout = {emmc::State::Full, {3584 * emmc::unit, 3584 * emmc::unit}};
  EmmcPreview full;
  full.Show(values, drives, texts);
  Check(!full.plan && !values.On(Setting::EmmcMode) && full.free.View() == "0 MiB", name, "a full device is read-only");
  return test::Finish();
}
