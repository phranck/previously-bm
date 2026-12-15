/**
 * @file boot_update.hpp
 * @brief Verify boot files before a kernel update and stage changed generations beside the running set.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_UPDATE_BOOT_UPDATE_HPP_
#define PRVSLY_INTERFACE_ADMIN_UPDATE_BOOT_UPDATE_HPP_

#include "interface/admin-crypto/sha256.hpp"
#include "interface/admin-disks/disk_store.hpp"
#include "interface/admin-disks/job_record.hpp"
#include "interface/admin-fetch/fetch.hpp"
#include "interface/admin-update/release_list.hpp"

#include <optional>
#include <span>
#include <string_view>

namespace prvsly::admin {

/// The mounted card or bootloader cannot safely select this generation.
inline constexpr std::string_view kReasonBootSwitchUnavailable = "setup.boot-switch-unavailable";

/// Files and digests selected from the same verified SHA256SUMS.
struct BootRelease {
  std::string_view version{};          ///< Expected kernel version.
  ReleaseAsset archive;                ///< Checked GitHub asset.
  crypto::Sha256Digest archive_digest; ///< Signed archive digest.
  ReleaseAsset kernel;                 ///< This board's kernel.
  crypto::Sha256Digest kernel_digest;  ///< Signed kernel digest.
  std::string_view kernel_name;        ///< The board's fixed filename.
};

/// Settings bound to a verified generation.
struct BootSettings {
  std::string_view original;  ///< Running selector.
  std::string_view config;    ///< Merged candidate.
  std::string_view command;   ///< Local command line.
  std::string_view version;   ///< Required kernel version.
};

/** @brief A fresh private directory, never inferred from free space or a partition number. */
class BootStage {
public:
  BootStage() = default;
  BootStage(const BootStage &) = delete;
  BootStage &operator=(const BootStage &) = delete;
  BootStage(BootStage &&) = delete;
  BootStage &operator=(BootStage &&) = delete;
  virtual ~BootStage() = default;

  /// @brief Whether this target is for boot. @return False for inspection only.
  [[nodiscard]] virtual bool Activates() const { return false; }
  /// @brief Publish a verified candidate for one trial. @param settings Card settings. @return False for scratch targets.
  virtual bool Publish(const BootSettings &settings) { static_cast<void>(settings); return false; }
  /// @brief Whether an install has a trial waiting. @return True only for a complete trial.
  [[nodiscard]] virtual bool Pending() const { return false; }
  /// @brief Verify and arm a pending trial. @return Whether to restart.
  virtual bool Arm() { return false; }

  /// @brief Available bytes before creating a generation. @return None on error.
  [[nodiscard]] virtual std::optional<std::uint64_t> FreeBytes() = 0;
  /// @brief Create a fresh private generation. @return False on collision or error.
  [[nodiscard]] virtual bool Begin() = 0;
  /// @brief Exclusively create a file. @param name A fixed relative path. @return Whether open.
  [[nodiscard]] virtual bool Open(std::string_view name) = 0;
  /// @brief Append a block. @param bytes Its data. @return Whether fully written.
  [[nodiscard]] virtual bool Write(std::span<const char> bytes) = 0;
  /// @brief Flush, close and independently hash the file. @return Its digest or none on error.
  [[nodiscard]] virtual std::optional<crypto::Sha256Digest> ReadBack() = 0;
  /// @brief Copy a verified DTB to kernel/ and hash the copy. @param name Root filename. @return Copy digest or none on error.
  [[nodiscard]] virtual std::optional<crypto::Sha256Digest> MirrorTree(std::string_view name) = 0;
  /// @brief Discard only the generation begun here, including any open file. @return Whether cleaned up.
  [[nodiscard]] virtual bool Discard() = 0;
};

/**
 * @brief Verify a release archive before any write, then compare the running set.
 * @param release A signed pair.
 * @param transport The release transport.
 * @param card The mounted inventory, only read.
 * @param isolated Private destination, optional on classic kernel-only clients.
 * @param record The update job.
 * @return An empty failure for a verified pending trial or a kernel-only install.
 */
[[nodiscard]] JobFailure CheckBootUpdate(const BootRelease &release, fetch::Transport &transport, DiskStore *card, BootStage *isolated, JobRecord &record);

}  // namespace prvsly::admin
#endif
