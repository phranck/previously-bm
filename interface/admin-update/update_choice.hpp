/**
 * @file update_choice.hpp
 * @brief Whether the machine looks for new releases on its own: the choice Preferences makes, and where it is kept.
 *
 * The choice belongs to the machine rather than to one browser, because the
 * machine is what looks, so it is kept beside the machine: on the Pi in a file
 * in the card's root (`CardUpdateChoice`), on the desktop and in a test in
 * memory (`MemoryUpdateChoice`). It is kept as the Python admin keeps it in
 * its `updates.json`, `{"automatic":false}` or `{"automatic":true}`, and a
 * machine looks until somebody says otherwise: anything but an object whose
 * `automatic` is `false`, no file and a file that cannot be read included,
 * reads as looking. Looking on its own never installs: the install is
 * always asked for (`POST /api/update`). The reading is pure, so
 * `update_choice_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_UPDATE_UPDATE_CHOICE_HPP_
#define PRVSLY_INTERFACE_ADMIN_UPDATE_UPDATE_CHOICE_HPP_

#include <cstddef>
#include <optional>
#include <string_view>

namespace prvsly::admin {

/// The choice to look on its own, as it is kept: `{"automatic":true}`.
inline constexpr std::string_view kUpdateChoiceAutomaticText = "{\"automatic\":true}";

/// The choice to look only when asked, as it is kept: `{"automatic":false}`.
inline constexpr std::string_view kUpdateChoiceManualText = "{\"automatic\":false}";

/// The most bytes of a kept choice that are read: `64`, room for either text with white space around it. A longer file is read as far as that, and then reads as looking.
inline constexpr std::size_t kUpdateChoiceBytesMax = 64;

/**
 * @brief Reads a choice somebody made: the body of `POST /api/updates`, as the Python admin's `_choose_how_updates_are_found()` reads it.
 * @param text The text, any text.
 * @return The value of `automatic` where @p text is a JSON object whose `automatic` is `true` or `false`; none for anything else, a choice nobody made.
 */
[[nodiscard]] std::optional<bool> ChoiceIn(std::string_view text);

/**
 * @brief Reads a kept choice, as the Python admin's `automatic()` reads `updates.json`.
 * @param text The file's text, any text.
 * @return `false` where @p text is a JSON object whose `automatic` is `false`; `true` for anything else.
 */
[[nodiscard]] bool AutomaticIn(std::string_view text);

/**
 * @brief The text a choice is kept as.
 * @param automatic Whether the machine looks on its own.
 * @return `kUpdateChoiceAutomaticText` or `kUpdateChoiceManualText`.
 */
[[nodiscard]] constexpr std::string_view UpdateChoiceText(bool automatic) { return automatic ? kUpdateChoiceAutomaticText : kUpdateChoiceManualText; }

/** @brief Where the choice is kept. */
class UpdateChoice {
public:
  UpdateChoice() = default;
  UpdateChoice(const UpdateChoice &) = delete;
  UpdateChoice &operator=(const UpdateChoice &) = delete;
  UpdateChoice(UpdateChoice &&) = delete;
  UpdateChoice &operator=(UpdateChoice &&) = delete;
  virtual ~UpdateChoice() = default;

  /**
   * @brief Reads the kept choice.
   * @return Whether the machine looks on its own: `true` where nothing was kept or it cannot be read (`AutomaticIn()`).
   */
  [[nodiscard]] virtual bool Automatic() = 0;

  /**
   * @brief Keeps a choice in place of the one kept.
   *
   * After a power cut during the call, the old choice or the new one is kept, never half of one.
   *
   * @param automatic Whether the machine is to look on its own.
   * @return `true` once the new choice is kept; `false` if it could not be, and then the old one stays.
   */
  [[nodiscard]] virtual bool Keep(bool automatic) = 0;
};

/** @brief The choice kept in memory: looking at the start, and forgotten when the program ends. */
class MemoryUpdateChoice final : public UpdateChoice {
public:
  /**
   * @brief The choice in memory.
   * @return It; `true` at the start.
   */
  [[nodiscard]] bool Automatic() override { return m_bAutomatic; }

  /**
   * @brief Keeps a choice in memory.
   * @param automatic The choice.
   * @return `true`, always.
   */
  [[nodiscard]] bool Keep(bool automatic) override {
    m_bAutomatic = automatic;
    return true;
  }

private:
  bool m_bAutomatic = true;  ///< The choice; `true`, looking, at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_UPDATE_UPDATE_CHOICE_HPP_
