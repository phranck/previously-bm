/**
 * @file emmc_runtime.hpp
 * @brief Mounted storage published at boot and one confirmation owned by the
 * emulator thread.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */
#ifndef PRVSLY_CORE_STORAGE_EMMC_RUNTIME_HPP_
#define PRVSLY_CORE_STORAGE_EMMC_RUNTIME_HPP_
#include "core/storage/emmc.hpp"
#include <string_view>
namespace prvsly::emmc {
/// Only the board with a mounted eMMC installs an allocator.
struct Runtime {
  void (*finished)(bool) = nullptr; ///< Release the progress display.
  Progress progress = nullptr; ///< Emulator-thread display callback.
  Layout layout{};     ///< Immutable until reboot.
  bool images = false; ///< The separate FAT32 file system mounted successfully.
  bool (*allocate)(const Plan &, unsigned) =
      nullptr;                     ///< Takes the physical device exclusively.
  std::optional<Plan> confirmed{}; ///< Consumed only after clean shutdown.
};
/// The mounted volume and the emulator thread's pending operation.
inline Runtime medium{};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): single boot medium, published before secondary cores start
/// The unique path of each native target. A colon cannot occur in a FAT name.
inline constexpr std::array<const char *, 7> paths{
    "/eMMC:0", "/eMMC:1", "/eMMC:2", "/eMMC:3",
    "/eMMC:4", "/eMMC:5", "/eMMC:6"};
/// Check both the target and its path. No alias can open another target.
/// @param id SCSI target.
/// @param path Configured disk name.
/// @return A region only for the matching native target.
inline Region Native(unsigned id, std::string_view path) {
  if (medium.layout.state != State::Ready || id >= paths.size() ||
      path != paths.at(id))
    return {};
  return medium.layout.plan.Guest(id);
}
/// Transfer only complete sectors inside the given validated region.
/// @param d Physical device.
/// @param r Assigned extent.
/// @param lba Relative sector.
/// @param data Whole sectors to transfer.
/// @return Whether the bounded transfer succeeded.
inline bool Read(CardDisk &d, Region r, unsigned lba,
                 std::span<std::uint8_t> data) {
  return r.Contains(lba, data.size()) &&
         d.Read(std::uint64_t{r.first} + lba, data);
}
/// Keep raw and FAT writes inside their assigned region.
/// @param d Physical device.
/// @param r Assigned extent.
/// @param lba Relative sector.
/// @param data Whole sectors to transfer.
/// @return Whether the bounded transfer succeeded.
inline bool Write(CardDisk &d, Region r, unsigned lba,
                  std::span<const std::uint8_t> data) {
  return r.Contains(lba, data.size()) &&
         d.Write(std::uint64_t{r.first} + lba, data);
}
} // namespace prvsly::emmc
#endif
