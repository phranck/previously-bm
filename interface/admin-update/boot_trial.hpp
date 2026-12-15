/**
 * @file boot_trial.hpp
 * @brief A one-shot trial on the current boot volume with a retained fallback.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */
#ifndef PRVSLY_INTERFACE_ADMIN_UPDATE_BOOT_TRIAL_HPP_
#define PRVSLY_INTERFACE_ADMIN_UPDATE_BOOT_TRIAL_HPP_

#include "interface/admin-update/boot_update.hpp"

#include <string>
#include <vector>

namespace prvsly::admin {

/// Last line of the private one-shot selector, also recognizable if its command line was lost.
inline constexpr std::string_view kTrialMarker = "# Previously firmware trial\n";

/// What happened when the admin started listening after a restart.
enum class TrialResult {
  Ordinary,   ///< No Previously trial.
  Promoted,   ///< The verified trial is now the default.
  Reverted,   ///< The default stayed in place or was restored.
  Repair,     ///< A card error prevented restoration.
};

/** @brief A private generation on the boot FAT. Only the file primitives and reboot flag are board-specific. */
class BootTrial : public BootStage {
public:
  /** @brief Bind the read side. @param card Mounted volume. @param kernel Fixed board filename. */
  BootTrial(DiskStore &card, std::string_view kernel) : m_card(card), m_kernel(kernel) {}

  std::optional<std::uint64_t> FreeBytes() override { return m_card.FreeBytes(); }
  bool Begin() override;
  bool Open(std::string_view name) override;
  std::optional<crypto::Sha256Digest> ReadBack() override;
  std::optional<crypto::Sha256Digest> MirrorTree(std::string_view name) override;
  bool Discard() override;
  bool Activates() const override { return true; }
  bool Pending() const override { return !m_ticket.empty(); }
  bool Arm() override;
  bool Publish(const BootSettings &settings) override;

  /**
   * @brief Revalidate the generation once networking, the card and the admin are up.
   * @param token The trial command-line option, empty on ordinary boots.
   * @param version Running kernel version.
   * @param trial Bootloader trial observation.
   * @return The selector outcome.
   */
  [[nodiscard]] TrialResult Confirm(std::string_view token, std::string_view version, bool trial);

protected:
  /// @brief Check the mounted medium and bootloader capability. @return Whether supported.
  virtual bool Supported() = 0;
  /// @brief Active Pi 4 firmware build ID. @return Hexadecimal hash or empty if unavailable.
  virtual std::string FirmwareHash() = 0;
  /// @brief Require absence, distinguishing errors. @param path Absolute path. @return True only if absent.
  virtual std::optional<bool> Missing(std::string_view path) = 0;
  /// @brief Overwrite the existing selector without unlinking or truncating. @param text Equal-length selector. @return Write outcome.
  virtual bool Select(std::string_view text) = 0;
  /// @brief Create exclusively. @param path Absolute path. @param directory Create a directory. @return Whether created.
  virtual bool Create(std::string_view path, bool directory) = 0;
  /// @brief Flush and close any open target. @return Whether successful.
  virtual bool Close() = 0;
  /// @brief Rename without replacement. @param from Current path. @param to New path. @return Whether successful.
  virtual bool Move(std::string_view from, std::string_view to) = 0;
  /// @brief Remove one entry created here. @param path Absolute path. @return Whether removed.
  virtual bool Remove(std::string_view path) = 0;
  /// @brief Request one boot with tryboot.txt. @return Whether accepted.
  virtual bool RequestTrial() = 0;

private:
  /// @brief Track each created entry. @param path Absolute path. @param directory Directory flag. @return Whether created.
  bool Add(const std::string &path, bool directory = false);
  /// @brief Write and verify a text file. @param path Absolute path. @param text Contents. @return Whether successful.
  bool Save(const std::string &path, std::string_view text);
  /// @brief Hash a bounded file. @param path Absolute path. @return Digest on success.
  std::optional<crypto::Sha256Digest> Digest(std::string_view path);
  /// @brief Check the loaded Pi 4 firmware against the staged ELF. @return True on a match or Pi 5.
  bool FirmwareMatches();
  /// @brief Bind both selectors, settings, firmware and kernel. @return A command-line token or empty on error.
  std::string Ticket();
  /// @brief Check trial metadata. @param token Expected ticket. @return Whether it still matches.
  bool Valid(std::string_view token);

  DiskStore &m_card;                  ///< Mounted card reader.
  std::string m_kernel;              ///< Board kernel name.
  std::string m_root;                ///< Absolute generation path including final slash.
  std::vector<std::string> m_owned;  ///< Only entries created by this install.
  std::string m_ticket;              ///< Expected one-shot token.
};

}  // namespace prvsly::admin
#endif
