/**
 * @file card_boot_trial.hpp
 * @brief Exclusive FAT files and the Raspberry Pi one-shot reboot flag.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */
#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_CARD_BOOT_TRIAL_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_CARD_BOOT_TRIAL_HPP_

#include "boards/raspberry-pi/storage/card.hpp"
#include "interface/admin-frame/platform.hpp"
#include "interface/admin-update/boot_trial.hpp"

namespace prvsly {

/// @brief Check whether the orderly restart needs the firmware notification. @return True after a trial request.
[[nodiscard]] bool FirmwareTrialRequested();

/// @brief Resolve a managed one-shot boot before launching the emulator on core 1.
/// @return False to restart through the previous selector without starting a guest.
[[nodiscard]] bool AwaitFirmwareTrial();

/** @brief A trial on the already mounted FAT, with no raw storage access. */
class CardBootTrial final : public admin::BootTrial {
public:
  using BootTrial::BootTrial;

  /// @brief Check the trial before accepting HTTP traffic. @param platform Running version.
  /// @return The result for the update route.
  [[nodiscard]] admin::TrialResult Started(admin::Platform &platform);
  bool Write(std::span<const char> bytes) override;

private:
  bool Supported() override;
  std::string FirmwareHash() override;
  std::optional<bool> Missing(std::string_view path) override;
  bool Create(std::string_view path, bool directory) override;
  bool Close() override;
  bool Move(std::string_view from, std::string_view to) override;
  bool Select(std::string_view text) override;
  bool Remove(std::string_view path) override;
  bool RequestTrial() override;

  card::File m_file;  ///< A new file owned by this trial only.
};

}  // namespace prvsly
#endif
