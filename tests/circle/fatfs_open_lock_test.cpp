/**
 * @file fatfs_open_lock_test.cpp
 * @brief Tests of FatFs's file lock as the board's options build it (`FF_FS_LOCK` and `FF_FS_LOCK_SHARED_OPENS` in
 *        `scripts/build/circle_options.mk`), on the FAT16 volume in memory of `tests/circle/stubs/fat16_volume.hpp`.
 *
 * A file that is open is neither removed nor renamed; once it is closed, it is renamed and removed. Opens of one file
 * share it, for reading and for writing alike. As many files as the kernel keeps open at once open together.
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include <ff.h>

#include <array>
#include <cstddef>
#include <cstdio>

#include "core/testing/check.hpp"
#include "tests/circle/stubs/fat16_volume.hpp"

namespace {

using prvsly::test::Check;

/// The test's name in its output.
constexpr const char *kName = "FatFs file lock";
/// The file the refusals are tried on.
constexpr const char *kHeld = "SD:/held.img";
/// The name `f_rename()` is asked to give it.
constexpr const char *kMoved = "SD:/moved.img";
/// The most files and folders the kernel keeps open at once, as issue #262 works it out: `39`, the emulator's 7 SCSI,
/// 2 magneto-optical and 1 floppy images, its sound recording and 2 brief opens, and the admin's log, 16 download
/// bodies, kernel upload, disc download, 2 disk store files and 5 brief opens.
constexpr std::size_t kKernelOpenAtOnce = 39;
/// The longest name `TestKernelFilesOpenAtOnce()` gives a file, with its NUL.
constexpr std::size_t kNameBytes = 32;

/**
 * @brief Makes an empty file.
 * @param path Its path.
 * @return Whether it was made.
 */
bool Make(const char *path) {
  FIL file{};
  return f_open(&file, path, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK && f_close(&file) == FR_OK;
}

/** @brief Checks that an open file is neither removed nor renamed, and is once it is closed. */
void TestOpenFileStays() {
  FIL reader{};
  Check(Make(kHeld) && f_open(&reader, kHeld, FA_READ) == FR_OK, kName, "a file is open for reading");
  Check(f_unlink(kHeld) == FR_LOCKED && f_stat(kHeld, nullptr) == FR_OK, kName,
        "an open file is not removed, and stays");
  Check(f_rename(kHeld, kMoved) == FR_LOCKED && f_stat(kMoved, nullptr) == FR_NO_FILE, kName,
        "an open file is not renamed");
  Check(f_close(&reader) == FR_OK && f_rename(kHeld, kMoved) == FR_OK && f_unlink(kMoved) == FR_OK, kName,
        "once it is closed, it is renamed and removed");
}

/**
 * @brief Checks that opens of one file share it: a file open for writing opens again for reading and for writing, is
 *        still neither removed nor renamed while any of them is open, and is removed once the last one is closed.
 */
void TestOpensShare() {
  FIL writer{};
  FIL reader{};
  FIL second_writer{};
  Check(Make(kHeld) && f_open(&writer, kHeld, FA_OPEN_APPEND | FA_WRITE) == FR_OK, kName, "a file is open for writing");
  Check(f_open(&reader, kHeld, FA_READ) == FR_OK, kName, "a file open for writing opens again for reading");
  Check(f_open(&second_writer, kHeld, FA_WRITE) == FR_OK, kName, "and again for writing");
  Check(f_close(&writer) == FR_OK && f_close(&reader) == FR_OK && f_unlink(kHeld) == FR_LOCKED &&
            f_rename(kHeld, kMoved) == FR_LOCKED,
        kName, "while one of its opens is left, it is neither removed nor renamed");
  Check(f_close(&second_writer) == FR_OK && f_unlink(kHeld) == FR_OK, kName, "once the last one is closed, it is removed");
}

/** @brief Checks that `kKernelOpenAtOnce` files open together, and closes them again. */
void TestKernelFilesOpenAtOnce() {
  std::array<FIL, kKernelOpenAtOnce> files{};
  std::size_t opened = 0;
  for (FIL &file : files) {
    std::array<char, kNameBytes> name{};
    static_cast<void>(std::snprintf(name.data(), name.size(), "SD:/open%zu.img", opened));
    if (f_open(&file, name.data(), FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) {
      break;
    }
    ++opened;
  }
  Check(opened == kKernelOpenAtOnce, kName, "as many files as the kernel keeps open at once open together");
  for (std::size_t index = 0; index < opened; ++index) {
    static_cast<void>(f_close(&files.at(index)));
  }
}

}  // namespace

/**
 * @brief Mounts the volume and runs the checks.
 * @return `0` when every check passed, `1` otherwise.
 */
int main() {
  prvsly::test::FormatFat16Volume();
  FATFS volume{};
  const bool mounted = f_mount(&volume, "SD:", 1) == FR_OK;
  Check(mounted, kName, "an empty volume mounts");
  if (mounted) {
    TestOpenFileStays();
    TestOpensShare();
    TestKernelFilesOpenAtOnce();
  }
  return prvsly::test::Finish();
}
