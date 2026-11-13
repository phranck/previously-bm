/**
 * @file memory_machine_store.hpp
 * @brief A place for the two files of the machine's configuration that keeps them in memory: the desktop's, and the tests'.
 *
 * Both files start absent. A test can make a file unreadable and make the
 * next replacement fail, so the routes' answers to a card that will not read
 * or write can be checked without a card.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_MACHINE_MEMORY_MACHINE_STORE_HPP_
#define PRVSLY_INTERFACE_ADMIN_MACHINE_MEMORY_MACHINE_STORE_HPP_

#include "core/memory/span_at.hpp"
#include "interface/admin-machine/machine_store.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace prvsly::admin {

/// How many files a store holds: `2`, one for each `StoredFile`.
inline constexpr std::size_t kStoredFiles = 2;

/** @brief A machine store in memory. */
class MemoryMachineStore final : public MachineStore {
public:
  /**
   * @brief Reads one file whole.
   * @param file Which file.
   * @param text Where its text goes; replaced only when the outcome is `kFound`.
   * @return `kFailed` after `MakeUnreadable()`; `kAbsent` for a file never written; `kFound` otherwise.
   */
  [[nodiscard]] ReadOutcome Read(StoredFile file, std::string &text) override {
    const Kept &kept = KeptOf(file);
    if (kept.unreadable) {
      return ReadOutcome::kFailed;
    }
    if (!kept.text) {
      return ReadOutcome::kAbsent;
    }
    text = *kept.text;
    return ReadOutcome::kFound;
  }

  /**
   * @brief Replaces one file with new text.
   * @param file Which file.
   * @param text The new text.
   * @return `false`, and the old text left as it was, after `FailNextReplace()` or for a text longer than `kStoredBytesMax`; `true` otherwise, and the file reads again.
   */
  [[nodiscard]] bool Replace(StoredFile file, std::string_view text) override {
    ++m_nReplaces;
    if (m_bFailNextReplace || text.size() > kStoredBytesMax) {
      m_bFailNextReplace = false;
      return false;
    }
    Kept &kept = KeptOf(file);
    kept.text = std::string(text);
    kept.unreadable = false;
    return true;
  }

  /**
   * @brief Replaces one file with new text only where it still holds what was read.
   *
   * A text `ChangeBeforeNextReplace()` gave is put in the file first, as another writer would put it between the caller's read and this call.
   *
   * @param file Which file.
   * @param change The file's text as the caller read it, and the new text.
   * @return `Replacement::kChanged` where the file holds anything other than what the caller read, or none; otherwise what `Replace()` answers, `kReplaced` for `true` and `kFailed` for `false`.
   */
  [[nodiscard]] Replacement ReplaceIfUnchanged(StoredFile file, const TextChange &change) override {
    if (m_ChangeBeforeReplace) {
      Put(file, *m_ChangeBeforeReplace);
      m_ChangeBeforeReplace.reset();
    }
    const std::optional<std::string> &now = KeptOf(file).text;
    if (!now || *now != change.was) {
      return Replacement::kChanged;
    }
    return Replace(file, change.becomes) ? Replacement::kReplaced : Replacement::kFailed;
  }

  /**
   * @brief Makes another writer change a file before the next `ReplaceIfUnchanged()` compares it.
   * @param text What the other writer puts in the file.
   */
  void ChangeBeforeNextReplace(std::string_view text) { m_ChangeBeforeReplace = std::string(text); }

  /**
   * @brief When one file was last written.
   * @param file Which file.
   * @return What `SetChangedAt()` set; none by default, as memory keeps no time.
   */
  [[nodiscard]] std::optional<std::int64_t> ChangedAt(StoredFile file) override { return KeptOf(file).changed_at; }

  /**
   * @brief Sets when a file was last written, as a card's file carries it.
   * @param file Which file.
   * @param seconds Seconds since 1970-01-01 00:00 UTC; none for a time nobody knows.
   */
  void SetChangedAt(StoredFile file, std::optional<std::int64_t> seconds) { KeptOf(file).changed_at = seconds; }

  /**
   * @brief Puts a text in a file without counting it as a replacement, as a file a card already holds.
   * @param file Which file.
   * @param text Its text.
   */
  void Put(StoredFile file, std::string_view text) {
    Kept &kept = KeptOf(file);
    kept.text = std::string(text);
    kept.unreadable = false;
  }

  /**
   * @brief Makes a file read as there and unreadable, until it is replaced or put.
   * @param file Which file.
   */
  void MakeUnreadable(StoredFile file) { KeptOf(file).unreadable = true; }

  /** @brief Makes the next `Replace()` fail, whichever file it is for. */
  void FailNextReplace() { m_bFailNextReplace = true; }

  /**
   * @brief A file's text as the store holds it.
   * @param file Which file.
   * @return The text; `std::nullopt` for a file never written.
   */
  [[nodiscard]] const std::optional<std::string> &Text(StoredFile file) const { return At(std::span<const Kept>{m_Files}, static_cast<std::size_t>(file)).text; }

  /**
   * @brief How often `Replace()` was called, failed or not.
   * @return The count; `0` at the start.
   */
  [[nodiscard]] unsigned Replaces() const { return m_nReplaces; }

private:
  /** @brief One file. */
  struct Kept {
    std::optional<std::string> text{};  ///< Its text; `std::nullopt`, an absent file, by default.
    bool unreadable = false;            ///< Whether it reads as there and unreadable; `false` by default.
    std::optional<std::int64_t> changed_at{};  ///< When it was last written, in seconds since 1970 UTC; none, a time nobody knows, by default.
  };

  /**
   * @brief The place of a file.
   * @param file Which file.
   * @return Its place in `m_Files`.
   */
  Kept &KeptOf(StoredFile file) { return At(std::span<Kept>{m_Files}, static_cast<std::size_t>(file)); }

  std::array<Kept, kStoredFiles> m_Files{};  ///< The two files, in the order of `StoredFile`; both absent at the start.
  bool m_bFailNextReplace = false;           ///< Whether the next `Replace()` fails; `false` at the start.
  std::optional<std::string> m_ChangeBeforeReplace{};  ///< What another writer puts in the file before the next `ReplaceIfUnchanged()` compares it; none at the start.
  unsigned m_nReplaces = 0;                  ///< The calls of `Replace()`; `0` at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_MACHINE_MEMORY_MACHINE_STORE_HPP_
