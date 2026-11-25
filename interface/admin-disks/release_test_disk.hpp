/**
 * @file release_test_disk.hpp
 * @brief A NeXT disk image in memory whose UFS holds the release file (`kVersionFilePath`), for the tests that ask which system a disk holds.
 *
 * The image is `next::MemoryNextImage`'s, with the directories `usr`, `lib`
 * and `NextStep` from the root down and `software_version` in the last, whose
 * contents lie in the image's last written fragment
 * (`kTestVersionFragment`). Only tests include this file.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_DISKS_RELEASE_TEST_DISK_HPP_
#define PRVSLY_INTERFACE_ADMIN_DISKS_RELEASE_TEST_DISK_HPP_

#include "core/next/memory_next_image.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace prvsly::admin {

/// What `/usr/lib/NextStep/software_version` holds on NeXTSTEP 3.3's disk: `3.3` and the build's name.
inline constexpr std::string_view kTestVersion33 = "3.3\nLightning9I\n";

/// What it holds on OPENSTEP 4.2's disk: `OPENSTEP 4.2 for Mach` and the build's name.
inline constexpr std::string_view kTestVersion42 = "OPENSTEP 4.2 for Mach\nLantern5V\n";

/// The fragment that holds the release file's contents: `40`, past every directory and inode, so an image cut short there still leads `next::FindNextFile()` to the file.
inline constexpr std::uint32_t kTestVersionFragment = 40;

/**
 * @brief A NeXT disk image whose root holds `/usr/lib/NextStep/software_version`.
 * @param version What the file holds, such as `kTestVersion33`.
 * @return The image's bytes, `next::kTestImageBytes` of them.
 */
[[nodiscard]] inline std::string NextDiskHolding(std::string_view version) {
  using next::kTestDirectoryBytes;
  using next::kTestDirectoryMode;
  using next::kTestRootInode;
  constexpr std::uint32_t kUsrInode = 3;
  constexpr std::uint32_t kLibInode = 4;
  constexpr std::uint32_t kNextStepInode = 5;
  constexpr std::uint32_t kVersionInode = 6;
  constexpr std::uint32_t kRootFragment = 32;
  constexpr std::uint32_t kUsrFragment = 33;
  constexpr std::uint32_t kLibFragment = 34;
  constexpr std::uint32_t kNextStepFragment = 35;
  next::MemoryNextImage image;
  next::PutTestLabelAndSuperblock(image);
  next::PutTestInode(image, kTestRootInode, kTestDirectoryMode, kTestDirectoryBytes, kRootFragment);
  next::PutTestDirectory(image, kRootFragment, {{kTestRootInode, "."}, {kTestRootInode, ".."}, {kUsrInode, "usr"}});
  next::PutTestInode(image, kUsrInode, kTestDirectoryMode, kTestDirectoryBytes, kUsrFragment);
  next::PutTestDirectory(image, kUsrFragment, {{kUsrInode, "."}, {kTestRootInode, ".."}, {kLibInode, "lib"}});
  next::PutTestInode(image, kLibInode, kTestDirectoryMode, kTestDirectoryBytes, kLibFragment);
  next::PutTestDirectory(image, kLibFragment, {{kLibInode, "."}, {kUsrInode, ".."}, {kNextStepInode, "NextStep"}});
  next::PutTestInode(image, kNextStepInode, kTestDirectoryMode, kTestDirectoryBytes, kNextStepFragment);
  next::PutTestDirectory(image, kNextStepFragment, {{kNextStepInode, "."}, {kLibInode, ".."}, {kVersionInode, "software_version"}});
  next::PutTestFile(image, kVersionInode, kTestVersionFragment, version);
  return image.Text();
}

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_DISKS_RELEASE_TEST_DISK_HPP_
