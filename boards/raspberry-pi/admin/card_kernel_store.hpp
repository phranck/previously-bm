/**
 * @file card_kernel_store.hpp
 * @brief The kernel uploaded through the admin, kept on the card: written piece by piece under a name of its own in the slot that does not start, verified, then switched to (`admin::PutKernelInPlace()`).
 *
 * The card has two slots for this board's kernel: the card's root and the
 * prefix folder `kKernelPrefixFolder`. `config.txt`'s prefix line is the
 * switch between them: turned on (`admin::kPrefixLineOn`) the firmware starts
 * the folder's kernel, and nothing if the folder has none; turned off
 * (`admin::kPrefixLineOff`) it starts the root's. A new kernel goes to the
 * other slot, with `card::kNewSuffix` after its name while it is written, and
 * its SHA-256 is kept as it arrives so the file is read back and compared
 * before the switch. What `config.txt` names, and how it is turned, is
 * `admin::PrefixSwitch`, which the host tests run over a card as `make card`
 * makes it; this file only reads and writes the card's files for it. A card
 * whose `config.txt` lacks the layout (`admin::CardConfigReady()`), or whose
 * prefix folder lacks the device trees, takes no kernel: nothing on it is
 * made or copied.
 *
 * Before a restart the admin asks the store whether the place `config.txt`
 * names holds a kernel, the one installed if there was an install
 * (`admin::StartCheck`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_CARD_KERNEL_STORE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_CARD_KERNEL_STORE_HPP_

#include "boards/raspberry-pi/storage/card.hpp"
#include "interface/admin-crypto/sha256.hpp"
#include "interface/admin-frame/start_check.hpp"
#include "interface/admin-kernel/kernel_place.hpp"
#include "interface/admin-kernel/kernel_store.hpp"
#include "interface/admin-kernel/prefix_switch.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly {

/// The prefix folder of the preferred slot, on the card: `"/kernel/"`. `sdcard/config.txt` names the same folder in its prefix line for both boards (`admin::kPrefixLineOn`), and `make card` puts the device trees into it; a change here changes those as well.
inline constexpr std::string_view kKernelPrefixFolder = "/kernel/";

/// What the firmware's device trees end with: `".dtb"`. The prefix folder is ready once it holds each one the card's root holds.
inline constexpr std::string_view kDeviceTreeSuffix = ".dtb";

#if RASPPI >= 5
/// The name of this board's kernel: `previously-pi5.img`, which `sdcard/config.txt` names for the Pi 5, and `BOARDS` in `tests/pi/testloop.py` knows the board by.
inline constexpr std::string_view kBoardKernelName = "previously-pi5.img";
#else
/// The name of this board's kernel: `previously-pi4.img`, which `sdcard/config.txt` names for the Pi 4, and `BOARDS` in `tests/pi/testloop.py` knows the board by.
inline constexpr std::string_view kBoardKernelName = "previously-pi4.img";
#endif

/** @brief The card as `admin::PutKernelInPlace()` and `admin::PrefixSwitch` ask it. */
class CardKernelFiles final : public admin::KernelFiles, public admin::ConfigFiles {
public:
  /**
   * @brief Whether a file is there.
   * @param path Its path on the card.
   * @return `true` if `card::Stat()` finds it.
   */
  [[nodiscard]] bool Exists(std::string_view path) override;

  /**
   * @brief Moves a file to a name that is not taken (`card::Rename()`).
   * @param from Its path.
   * @param to Its new path.
   * @return `true` once the file has its new path.
   */
  [[nodiscard]] bool Rename(std::string_view from, std::string_view to) override;

  /**
   * @brief Removes a file (`card::Remove()`).
   * @param path Its path.
   * @return `true` once there is none, also if there was none.
   */
  [[nodiscard]] bool Remove(std::string_view path) override;

  /**
   * @brief Reads a file back whole and hashes it.
   * @param path Its path.
   * @return Its SHA-256; `std::nullopt` if it cannot be opened or read.
   */
  [[nodiscard]] std::optional<crypto::Sha256Digest> Digest(std::string_view path) override;

  /**
   * @brief What the card's `config.txt` names as `os_prefix`.
   * @return `admin::PrefixSwitch::State()`.
   */
  [[nodiscard]] admin::PrefixState Prefix() override;

  /**
   * @brief Whether `kKernelPrefixFolder` holds every device tree the card's root holds.
   * @return `true` if it does, also for a root without device trees; `false` if one is missing there or the root cannot be listed.
   */
  [[nodiscard]] bool DeviceTreesReady() override;

  /**
   * @brief Whether the card's `config.txt` has the layout an install needs.
   * @return `admin::PrefixSwitch::Ready()`.
   */
  [[nodiscard]] bool ConfigReady() override;

  /**
   * @brief Makes `config.txt` name `kKernelPrefixFolder`.
   * @return `admin::PrefixSwitch::Name()`.
   */
  [[nodiscard]] bool NamePrefix() override;

  /**
   * @brief Turns `config.txt`'s prefix line off.
   * @return `admin::PrefixSwitch::Unname()`.
   */
  [[nodiscard]] bool UnnamePrefix() override;

  /**
   * @brief Reads a file whole (`card::File`).
   * @param path Its path on the card.
   * @param room Where its bytes go.
   * @return A view of them in @p room; `std::nullopt` if it cannot be opened or read, or holds more than @p room.
   */
  [[nodiscard]] std::optional<std::string_view> ReadWhole(std::string_view path, std::span<char> room) override;

  /**
   * @brief Writes bytes over a file where it stands: opened to write without emptying it, so it keeps its length and every other byte.
   * @param path Its path.
   * @param edit Where and what.
   * @return `true` once written and closed; `false` if the card refused a step.
   */
  [[nodiscard]] bool WriteAt(std::string_view path, const admin::ConfigEdit &edit) override;

private:
  admin::PrefixSwitch m_Switch{*this};  ///< `config.txt`'s switch over this card.
};

/** @brief The place on the card a kernel is kept while it arrives, and the answer to whether the next start finds a kernel. */
class CardKernelStore final : public admin::KernelStore, public admin::StartCheck {
public:
  /**
   * @brief A store for this board's kernel, `kBoardKernelName` in the root and in `kKernelPrefixFolder`.
   */
  CardKernelStore();

  /**
   * @brief Starts a new kernel: opens the incoming file of the slot that does not start, empty.
   * @return `true` if the card opened it; `false` if not, and before anything is written if `config.txt` lacks the layout or that slot is the prefix folder and it lacks the device trees (the log says which).
   */
  [[nodiscard]] bool Begin() override;

  /**
   * @brief Writes a piece at the end of the incoming file, and adds it to the digest.
   * @param bytes The piece.
   * @return `true` once all of it is written; `false` if the card is full or the file is not open.
   */
  [[nodiscard]] bool Append(std::span<const char> bytes) override;

  /**
   * @brief Closes the incoming file, verifies it and switches the firmware to it (`admin::PutKernelInPlace()`), and logs its bytes, the seconds the card took to write them, the place it was written to, the switch made and the `os_prefix` `config.txt` names after it.
   * @return `true` once the firmware starts the new kernel, whose digest the next `KernelStartable()` asks for; `false` if the card refused a step or the file is not what was sent.
   */
  [[nodiscard]] bool Commit() override;

  /** @brief Closes the incoming file and removes it; the kernel that starts stays. */
  void Discard() override;

  /**
   * @brief Whether the place `config.txt` names holds a kernel that reads whole, and after an install the one installed (`admin::KernelStartable()`); it reads the kernel back.
   * @return `true` if it does; `false` otherwise, and the log says which kernel is missing.
   */
  [[nodiscard]] bool KernelStartable() override;

  /**
   * @brief The kernel the firmware starts by `config.txt`'s prefix line (`admin::BootedSlot()`).
   * @return The path of the prefix folder's kernel or of the root's.
   */
  [[nodiscard]] std::string_view StartedKernel();

  /** @brief Logs what `config.txt` names and the kernel the firmware started by it; `LogKernelPlace()` asks it at a start. */
  void LogPlace();

private:
  /**
   * @brief The incoming name of the slot being written.
   * @return `root_incoming` or `preferred_incoming` of `m_Paths`, as `m_Target` says.
   */
  [[nodiscard]] std::string_view Incoming() const;

  std::array<char, card::kPathBytes> m_Root{};               ///< The root's kernel, `/` and `kBoardKernelName`.
  std::array<char, card::kPathBytes> m_RootIncoming{};       ///< Its incoming name, with `card::kNewSuffix`.
  std::array<char, card::kPathBytes> m_Preferred{};          ///< The prefix folder's kernel.
  std::array<char, card::kPathBytes> m_PreferredIncoming{};  ///< Its incoming name, with `card::kNewSuffix`.
  admin::KernelPaths m_Paths;                                ///< Views of the four names above.
  admin::KernelSlot m_Target = admin::KernelSlot::kRoot;     ///< The slot being written, which `Begin()` sets; the root by default.
  card::File m_File;                                         ///< The incoming file while it is written; closed at the start.
  crypto::Sha256 m_Hash;                                     ///< The digest of the pieces written since `Begin()`.
  std::optional<crypto::Sha256Digest> m_Installed;           ///< The digest of the last kernel `Commit()` switched to; `std::nullopt` until one, and then any kernel in the named place lets a restart go ahead.
  CardKernelFiles m_Files;                                   ///< The card, as the replacement asks it.
  std::size_t m_nWrittenBytes = 0;                           ///< The bytes `Append()` has written since `Begin()`; `0` at the start.
  double m_fWriteSeconds = 0.0;                              ///< The seconds the card took for them, which `Commit()` logs; `0` at the start.
};

/**
 * @brief Logs, at a start, the `os_prefix` `config.txt` names or that it names none, and the kernel the firmware started by its rule.
 *
 * The kernel cannot ask the firmware which file it loaded, so the second line
 * is `admin::BootedSlot()` over the card as it is now.
 */
void LogKernelPlace();

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_CARD_KERNEL_STORE_HPP_
