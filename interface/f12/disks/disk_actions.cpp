/**
 * @file disk_actions.cpp
 * @brief Insert Disk...'s and New Blank Disk...'s work with the card: see
 *        `disk_actions.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/disks/disk_actions.hpp"

#include "core/next/next_folder.hpp"
#include "core/text/text_line.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "host/log.h"
#include "interface/f12/menu_settings.hpp"

#include <array>
#include <string_view>

namespace prvsly::f12 {

namespace {

/// What the log says of a disk that did not go into the drive, after the
/// disk's path.
constexpr std::string_view kNotPutIn = " could not be put into the drive";

/**
 * @brief Tells the log that a disk could not be had.
 * @param what The disk: its path or its file name.
 * @param problem What went wrong, as a clause that follows @p what.
 */
void LogDiskProblem(std::string_view what, std::string_view problem) {
  TextLine line;
  line << "Control Board: " << what << problem;
  prvsly_log(line.CString());
}

/**
 * @brief Puts a disk image into the drive the Disks panel shows. The log hears
 *        of one that could not be put in.
 * @param values The values, whose list chooses the drive.
 * @param drives The drives as the menu has them.
 * @param path The image's path as Previous's settings hold it.
 */
void InsertIntoDrive(MenuValues &values, machine::Drives &drives, std::string_view path) {
  if (!InsertDisk(values, drives, path)) {
    LogDiskProblem(path, kNotPutIn);
  }
}

}  // namespace

void InsertChosenDisk(const next::CardBrowser &browser, MenuValues &values, machine::Drives &drives) {
  std::array<char, next::kCardPathBytes> relative{};
  std::array<char, next::kCardPathBytes> path{};
  if (!browser.ImagePath(relative)) {
    LogDiskProblem(relative.data(), kNotPutIn);
    return;
  }
  prvsly_next_card_path(path.data(), static_cast<unsigned>(path.size()), "", relative.data());
  InsertIntoDrive(values, drives, path.data());
}

void CreateBlankDisk(const next::BlankDisk &blank, MenuValues &values, machine::Drives &drives, machine::BlankProgress progress,
                     void *context) {
  std::array<char, next::kCardPathBytes> path{};
  switch (machine::MakeBlankDisk(blank, path, progress, context)) {
    case machine::BlankOutcome::Made:
      InsertIntoDrive(values, drives, path.data());
      break;
    case machine::BlankOutcome::NotWritten:
      LogDiskProblem(blank.file, " was not written: the card may be full");
      break;
    case machine::BlankOutcome::NotCreated:
      LogDiskProblem(blank.file, " could not be made on the card");
      break;
  }
}

}  // namespace prvsly::f12
