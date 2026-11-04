/**
 * @file saved_configurations.hpp
 * @brief The configurations somebody saved: the User ones, read from and
 *        written as the text of their one file.
 *
 * The eleven of the catalogue cannot be changed, so there is always a known
 * set to go back to; anything put together in the Config Editor is kept here
 * under a name its owner gave it. The admin reads the file and replaces it;
 * this turns its text into a list, changes the list, and turns the list back
 * into the text the Python admin writes, `{"version": 1, "machines": [...]}`
 * indented by two spaces. Every machine read is settled, so a file somebody
 * edited by hand comes back as the machine Previous would run.
 *
 * A name is the configuration's identifier as well: a second one would have
 * to be kept in step with it, and a name the catalogue already uses is
 * refused.
 *
 * Pure, so `saved_configurations_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_MACHINE_SAVED_CONFIGURATIONS_HPP_
#define PRVSLY_INTERFACE_ADMIN_MACHINE_SAVED_CONFIGURATIONS_HPP_

#include "interface/admin-json/json_reader.hpp"
#include "interface/admin-machine/machine_catalogue.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace prvsly::admin {

/// What the file says about itself: `1`. Nothing reads it yet; it is written
/// so a later format has something to tell itself apart by.
inline constexpr std::int64_t kSavedVersion = 1;

/// The most characters a name holds: `48`. A name is read under an icon in
/// the File Viewer, whose tile is 96 pixels wide.
inline constexpr std::size_t kLongestName = 48;

/// The most configurations the file holds: `64`, more than a shelf of the
/// File Viewer shows at once.
inline constexpr std::size_t kSavedMachinesMax = 64;

/// The most bytes the file holds: `65536`. Sixty-four configurations with the
/// longest names in four-byte characters take about 40000 as the admin writes
/// them, which leaves room for a file somebody edited by hand.
inline constexpr std::size_t kSavedFileBytesMax = 65536;

/// The values one configuration may take in the file, every array, object,
/// key and string counted: `48`. One as the admin writes it takes 36; the rest
/// is room for the keys of an older entry or of a hand edit.
inline constexpr std::size_t kSavedNodesPerMachine = 48;

/// The values of the document around the configurations: `8`. The admin
/// writes five.
inline constexpr std::size_t kSavedDocumentNodes = 8;

/// The most values the file may hold: `3080`, the table it is read into.
inline constexpr std::size_t kSavedNodesMax = kSavedDocumentNodes + kSavedMachinesMax * kSavedNodesPerMachine;

/// The spaces each level of the file is indented by: `2`, as the Python admin
/// writes it.
inline constexpr std::size_t kSavedIndent = 2;

/** @brief One configuration somebody saved. */
struct SavedMachine {
  std::string name{};                          ///< Its name, which is its identifier too, without blanks around it; empty by default.
  SettledMachine machine = Settle(Machine{});  ///< The machine; the default `Machine` settled by default.
};

/** @brief The configurations a file holds, or why it could not be read. */
struct SavedRead {
  std::optional<std::vector<SavedMachine>> machines{};  ///< Every configuration in the order they were saved; `std::nullopt` where the text cannot be read.
  std::string_view detail{};                             ///< Why it cannot be read, in English, for `kReasonSavedNotReadable`; empty where it reads.
};

/**
 * @brief Reads the file's text.
 *
 * The text is JSON, at most `kSavedFileBytesMax` bytes and `kSavedNodesMax`
 * values, whose object holds an array `machines` of at most
 * `kSavedMachinesMax` objects, each with a string `name` that is not blank.
 * Everything else about an entry is read by `MachineFromValues()` and
 * settled, since `Settle()` decides which values a machine may hold and a
 * name is the one thing nothing can be corrected into. The file not being
 * there is no text and is the caller's: it holds nothing.
 *
 * @param text The file's text, any bytes.
 * @return The configurations, or why the text cannot be read.
 */
[[nodiscard]] SavedRead ParseSaved(std::string_view text);

/**
 * @brief The file's text for a list of configurations.
 * @param machines The configurations, in order.
 * @return The text, as the Python admin's `json.dumps(..., ensure_ascii=False,
 *         indent=2)` writes it and a line end; `std::nullopt` where the list
 *         holds more than `kSavedMachinesMax` or the text would pass
 *         `kSavedFileBytesMax`, which the admin answers with
 *         `kReasonSavedCouldNotWrite`.
 */
[[nodiscard]] std::optional<std::string> SerializeSaved(std::span<const SavedMachine> machines);

/**
 * @brief The saved configuration of an identifier.
 * @param machines The configurations.
 * @param identifier What a request named, which for a saved configuration is
 *        its name, case and all.
 * @return The configuration, a view into @p machines, or `nullptr` where none
 *         is called so: a catalogue identifier is none, since the eleven do
 *         not live in this list.
 */
[[nodiscard]] const SavedMachine *FindSaved(std::span<const SavedMachine> machines, std::string_view identifier);

/** @brief What a change to the list came to. */
struct SavedChange {
  bool done = false;                     ///< Whether the list changed, which the admin then writes; `false` by default.
  std::string_view reason{};             ///< One of the `kReasonSaved` reasons of `interface/admin-frame/reasons.hpp`; empty by default.
  std::vector<SavedMachine> machines{};  ///< The list after the change where it is done; empty by default and where it is not.
  std::string name{};                    ///< The name kept, given, taken away or found taken, for the answer; empty by default.
  std::string was{};                     ///< The name a renamed configuration had; empty by default.
};

/** @brief The members a request to save a configuration posts, each none where it was not posted. */
struct SaveRequest {
  /// `name`: a string, read without the blanks around it; anything else is no name.
  std::optional<json::Value> name{};
  /// `configuration`: the values, as `MachineFromValues()` reads them.
  std::optional<json::Value> configuration{};
  /// `replacing`: none or `null` adds a new configuration, as one opened from
  /// the catalogue becomes; the name of a saved one replaces it, under the
  /// same name or a new one; anything else names no saved one.
  std::optional<json::Value> replacing{};
};

/**
 * @brief Keeps a configuration under a name.
 *
 * A name is refused, in this order, where it is empty, longer than
 * `kLongestName` characters, holds a `/` or a character below a blank, or is
 * a catalogue machine's name or identifier or another saved configuration's
 * name, in any case.
 *
 * @param machines The configurations saved now.
 * @param request What the request posted; the configuration is settled.
 * @return `kReasonSavedKept` and the list, or `kReasonSavedNoSuch` where
 *         `replacing` names none, or the name's refusal.
 */
[[nodiscard]] SavedChange SaveMachine(std::span<const SavedMachine> machines, const SaveRequest &request);

/** @brief The members a request to rename a saved configuration posts, each none where it was not posted. */
struct RenameRequest {
  /// `machine`: the name it has now, a string; anything else names none.
  std::optional<json::Value> machine{};
  /// `name`: the new name, as `SaveRequest::name` is read and refused; its
  /// own name is not taken by itself.
  std::optional<json::Value> name{};
};

/**
 * @brief Gives a saved configuration another name, its settings alone.
 * @param machines The configurations saved now.
 * @param request What the request posted.
 * @return `kReasonSavedRenamed` with the name and the one it had, or
 *         `kReasonSavedNoSuch`, or the name's refusal.
 */
[[nodiscard]] SavedChange RenameMachine(std::span<const SavedMachine> machines, const RenameRequest &request);

/**
 * @brief Takes a saved configuration away.
 *
 * `previous.cfg` is no part of this, so a machine running that configuration
 * goes on running it.
 *
 * @param machines The configurations saved now.
 * @param identifier The `machine` a request posted.
 * @return `kReasonSavedRemoved` with its name, or `kReasonSavedNoSuch`.
 */
[[nodiscard]] SavedChange RemoveMachine(std::span<const SavedMachine> machines, const std::optional<json::Value> &identifier);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_MACHINE_SAVED_CONFIGURATIONS_HPP_
