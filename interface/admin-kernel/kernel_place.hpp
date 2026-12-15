/**
 * @file kernel_place.hpp
 * @brief How a new kernel, written whole and verified beside the running one, takes its place, so a kernel that starts is on the card at every moment.
 *
 * The card has two places for the kernel: its root, and the prefix folder
 * `kernel/`. With `os_prefix=kernel/` in `config.txt` the firmware loads the
 * kernel from the folder, without it from the root. The Raspberry Pi
 * documentation (`config_txt/boot.adoc`) says the firmware ignores a prefix
 * whose folder holds no kernel; next4 showed it does not, and starts nothing
 * (check 2 at `a66ac5c`). So `config.txt` names the prefix exactly while the
 * folder holds a kernel, and its prefix line is the switch both ways: the
 * line reads `kPrefixLineOn` or `kPrefixLineOff`, which are as long as each
 * other, so one is written over the other in place and the file keeps its
 * length.
 *
 * A card has this layout from `make card` on (`card/config.txt`, and the
 * device trees in `kernel/`), and an install never makes it: a card whose
 * `config.txt` does not have it (`CardConfigReady()`), or whose `kernel/`
 * lacks the device trees, takes no kernel. On a card that has it, an install
 * writes the new kernel to the place that does not start, under a name of its
 * own, verifies it against the digest of what was sent, renames it into its
 * place, and then turns the line. The old kernel is removed only after that.
 *
 * The steps know nothing of the card, so `kernel_place_test.cpp` tests every
 * state the card passes through on the host; the Pi's card is
 * `CardKernelFiles` in `boards/raspberry-pi/admin/card_kernel_store.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_KERNEL_KERNEL_PLACE_HPP_
#define PRVSLY_INTERFACE_ADMIN_KERNEL_KERNEL_PLACE_HPP_

#include "interface/admin-crypto/sha256.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace prvsly::admin {

/// The prefix line turned on: `"os_prefix=kernel/"`; the folder is `kKernelPrefixFolder` of `boards/raspberry-pi/admin/card_kernel_store.hpp` without its leading `/`.
inline constexpr std::string_view kPrefixLineOn = "os_prefix=kernel/";

/// The prefix line turned off: `"#os_prefix=kernel"`, a comment the firmware skips, exactly as long as `kPrefixLineOn`. `card/config.txt` ships it so, since a new card's kernel is in the root.
inline constexpr std::string_view kPrefixLineOff = "#os_prefix=kernel";

/// The folder `kPrefixLineOn` names: `"kernel/"`, as `config.txt` writes it after `os_prefix=`.
inline constexpr std::string_view kPrefixFolder = "kernel/";

/** @brief What `config.txt` names as `os_prefix`. */
enum class PrefixState : std::uint8_t {
  kNone,          ///< No prefix: the firmware starts the root's kernel; the default.
  kKernelFolder,  ///< `kPrefixFolder`: the firmware starts the kernel there, and nothing if it has none.
  kOther,         ///< Some other prefix, which no install made: the firmware starts a kernel neither slot is.
  kUnreadable,    ///< `config.txt` cannot be read whole, so what the firmware starts is not known.
};

/** @brief Bytes to write over a file in place. */
struct ConfigEdit {
  std::size_t offset = 0;    ///< Where they go, in bytes from the file's start; `0` by default.
  std::string_view bytes{};  ///< What goes there, as many bytes as were there before; empty by default.
};

/**
 * @brief The folder a `config.txt` names as `os_prefix`.
 *
 * Only a line of its own counts, so `#os_prefix=...` does not, and of two
 * the later one, as the firmware reads the file in order. The sections it
 * stands in (`[pi4]`, `[all]`) are not looked at.
 *
 * @param config The file's text.
 * @return The value after `os_prefix=`, a view into @p config without a line end; `std::nullopt` if no line names one.
 */
[[nodiscard]] std::optional<std::string_view> OsPrefixOf(std::string_view config);

/**
 * @brief The edit that turns `config.txt`'s prefix line on or off.
 * @param config The file's text.
 * @param named `true` to turn it on, `false` to turn it off.
 * @return The line's place and its other form; `std::nullopt` if no line of its own holds the form to be turned, as on a card without the line or with the line already turned.
 */
[[nodiscard]] std::optional<ConfigEdit> PrefixLineEdit(std::string_view config, bool named);

/**
 * @brief Recognize only the private firmware layout with both matching firmware selectors.
 * @param config The complete boot configuration.
 * @return The generation folder including its trailing slash, or empty for a classic or unknown card.
 */
[[nodiscard]] std::string_view BootFolder(std::string_view config);

/// The bytes the card writes at once: `512`, one FAT sector. The switch must fit in one write.
inline constexpr std::size_t kCardSectorBytes = 512;

/**
 * @brief Whether a `config.txt` has the layout an install needs.
 *
 * It has exactly one prefix line, a line of its own that reads `os_prefix=`
 * or `#os_prefix=` at its start. That line is `kPrefixLineOn` or
 * `kPrefixLineOff`, and it lies within one sector of the card
 * (`EditInOneSector()`), so an install can turn it in place.
 * `card/config.txt`, which `make card` puts on every card, has it with the
 * line off. Nothing else in the file is looked at.
 *
 * @param config The file's text.
 * @return `true` if it has the layout; `false` otherwise.
 */
[[nodiscard]] bool CardConfigReady(std::string_view config);

/**
 * @brief Whether an edit lies within one sector of the card.
 *
 * A line turned in place across two sectors takes two writes, and a power cut
 * between them leaves it half old and half new: `os_prefix=kernel` with the
 * old line's `l` after it names a folder `kernell` that does not exist, and
 * the firmware starts nothing. Physical power loss remains unqualified. `card/config.txt` puts its prefix line within one.
 *
 * @param edit The edit.
 * @return `true` if its first and last byte are in the same `kCardSectorBytes` of the file, also for no bytes; `false` otherwise.
 */
[[nodiscard]] bool EditInOneSector(const ConfigEdit &edit);

/** @brief What the replacement asks of the card. */
class KernelFiles {
public:
  KernelFiles() = default;
  KernelFiles(const KernelFiles &) = delete;
  KernelFiles &operator=(const KernelFiles &) = delete;
  KernelFiles(KernelFiles &&) = delete;
  KernelFiles &operator=(KernelFiles &&) = delete;
  virtual ~KernelFiles() = default;

  /**
   * @brief Whether a file is there.
   * @param path Its path on the card, from its root.
   * @return `true` if it is; `false` if not, and if the card cannot say.
   */
  [[nodiscard]] virtual bool Exists(std::string_view path) = 0;

  /**
   * @brief Moves a file to a name that is not taken.
   * @param from Its path.
   * @param to Its new path, which must not be taken.
   * @return `true` once the file has its new path; `false` if @p from is missing, @p to is taken, or the card refused.
   */
  [[nodiscard]] virtual bool Rename(std::string_view from, std::string_view to) = 0;

  /**
   * @brief Removes a file.
   * @param path Its path.
   * @return `true` once there is no file at @p path, also if there was none; `false` if the card refused.
   */
  [[nodiscard]] virtual bool Remove(std::string_view path) = 0;

  /**
   * @brief The digest of a file as the card holds it, read back whole.
   * @param path Its path.
   * @return Its SHA-256; `std::nullopt` if it is not there or cannot be read.
   */
  [[nodiscard]] virtual std::optional<crypto::Sha256Digest> Digest(std::string_view path) = 0;

  /**
   * @brief What the card's `config.txt` names as `os_prefix` (`PrefixSwitch::State()` on the Pi).
   * @return `PrefixState::kKernelFolder` if the firmware loads the kernel from the prefix folder; another `PrefixState` otherwise.
   */
  [[nodiscard]] virtual PrefixState Prefix() = 0;

  /**
   * @brief Whether the prefix folder holds the device trees the firmware wants beside a kernel there.
   * @return `true` if it holds each device tree the card's root holds; `false` otherwise.
   */
  [[nodiscard]] virtual bool DeviceTreesReady() = 0;

  /**
   * @brief Whether the card's `config.txt` has the layout an install needs (`CardConfigReady()`).
   * @return `true` if it has; `false` if not, and if it cannot be read whole.
   */
  [[nodiscard]] virtual bool ConfigReady() = 0;

  /**
   * @brief Turns `config.txt`'s prefix line on in place (`kPrefixLineOn`), which switches the card to the folder's kernel.
   * @return `true` once `config.txt` names the prefix; `false` if the card refused, and then it holds what it held.
   */
  [[nodiscard]] virtual bool NamePrefix() = 0;

  /**
   * @brief Turns `config.txt`'s prefix line off in place (`kPrefixLineOff`), which switches the card to the root's kernel.
   * @return `true` once `config.txt` names no prefix; `false` if the card refused, and then it holds what it held.
   */
  [[nodiscard]] virtual bool UnnamePrefix() = 0;
};

/** @brief The two places a kernel can be started from. */
enum class KernelSlot : std::uint8_t {
  kRoot,       ///< The card's root, which the firmware starts while `config.txt` names no prefix; the default.
  kPreferred,  ///< The prefix folder, which the firmware starts while `config.txt` names it.
};

/** @brief Which step switched the firmware to a new kernel, for the log. */
enum class KernelSwitch : std::uint8_t {
  kNone,           ///< No switch: the kernel did not verify or a step was refused; the default.
  kNamedPrefix,    ///< The new kernel was put into the prefix folder, and then `config.txt` named the prefix.
  kUnnamedPrefix,  ///< The new kernel was put into the root, and then `config.txt`'s prefix line was turned off.
};

/** @brief What an install did. */
struct KernelPlacement {
  KernelSwitch made = KernelSwitch::kNone;  ///< The switch made; `kNone` by default, for none.

  /** @brief Whether the firmware starts the new kernel. @return `true` for any switch but `kNone`. */
  explicit operator bool() const { return made != KernelSwitch::kNone; }
};

/** @brief The names a replacement uses. */
struct KernelPaths {
  std::string_view root{};                ///< The kernel in the root, such as `/previously-pi5.img`; empty by default.
  std::string_view root_incoming{};       ///< A new kernel on its way to the root, such as `/previously-pi5.img.new`; empty by default.
  std::string_view preferred{};           ///< The kernel in the prefix folder, such as `/kernel/previously-pi5.img`; empty by default.
  std::string_view preferred_incoming{};  ///< A new kernel on its way to the prefix folder, such as `/kernel/previously-pi5.img.new`; empty by default.
};

/**
 * @brief The slot the firmware starts now.
 * @param files The card.
 * @param paths The names; not looked at, since `config.txt` alone decides.
 * @return `KernelSlot::kPreferred` if `config.txt` names `kPrefixFolder`; `KernelSlot::kRoot` otherwise.
 */
[[nodiscard]] KernelSlot BootedSlot(KernelFiles &files, const KernelPaths &paths);

/**
 * @brief The slot a new kernel is written to: the one that does not start.
 * @param files The card.
 * @param paths The names.
 * @return The other slot than `BootedSlot()`.
 */
[[nodiscard]] KernelSlot TargetSlot(KernelFiles &files, const KernelPaths &paths);

/**
 * @brief Whether the kernel the firmware would start next is there, and the one expected.
 * @param files The card.
 * @param paths The names.
 * @param expected The digest the kernel must have, as after an install; `std::nullopt` asks only that a kernel is there.
 * @return `true` if the place `config.txt` names holds a kernel that reads whole, of @p expected if given; `false` otherwise, also if `config.txt` names a prefix other than `kPrefixFolder` or cannot be read.
 */
[[nodiscard]] bool KernelStartable(KernelFiles &files, const KernelPaths &paths, const std::optional<crypto::Sha256Digest> &expected);

/**
 * @brief Verifies the new kernel and switches the firmware to it, the old one removed last.
 *
 * The new kernel waits under the target slot's incoming name. If its digest is
 * not @p expected, if `config.txt` lacks the layout (`KernelFiles::ConfigReady()`),
 * or if the target is the prefix folder and it lacks the device trees, the
 * new kernel is removed and nothing else changes. Otherwise the target slot is
 * cleared of a kernel that does not start and the new kernel is renamed into
 * it. Then the switch: naming the prefix in `config.txt` for the folder,
 * turning it off for the root. The old kernel is removed after it.
 *
 * @param files The card.
 * @param paths The names.
 * @param target The slot the new kernel was written to, `TargetSlot()`'s.
 * @param expected The digest of the kernel that was sent.
 * @return The switch made; `KernelSwitch::kNone` if the kernel does not verify, the card lacks the layout, or a step was refused, and then the firmware starts what it started before.
 */
[[nodiscard]] KernelPlacement PutKernelInPlace(KernelFiles &files, const KernelPaths &paths, KernelSlot target, const crypto::Sha256Digest &expected);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_KERNEL_KERNEL_PLACE_HPP_
