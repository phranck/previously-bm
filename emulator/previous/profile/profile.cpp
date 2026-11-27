/**
 * @file profile.cpp
 * @brief Where the emulator's thread spends its time: see `profile.h`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/profile/profile.h"

#include "core/memory/span_at.hpp"

#include <array>
#include <cstddef>
#include <span>

namespace {

/// The kinds there are: `PRVSLY_PROFILE_KINDS`, `6`. It sizes `s_Kinds`, so a
/// kind added before `PRVSLY_PROFILE_KINDS` needs its name there as well.
constexpr std::size_t kKinds = PRVSLY_PROFILE_KINDS;
/// The parts of showing the frames there are: `PRVSLY_FRAME_PARTS`, `6`. It
/// sizes `s_Parts`, so a part added before `PRVSLY_FRAME_PARTS` needs its
/// name there as well.
constexpr std::size_t kParts = PRVSLY_FRAME_PARTS;

/**
 * @brief The time added up for each entry of an enum, and the log's word for
 *        each.
 * @tparam Count The entries the enum has before its count, from `1` up.
 */
template <std::size_t Count>
class Sums {
public:
  /**
   * @brief Sums that all start at `0`.
   * @param names The log's word for each entry, in the enum's order.
   */
  explicit constexpr Sums(const std::array<const char *, Count> &names) noexcept : m_Names(names) {}

  /**
   * @brief Adds time to an entry.
   * @param entry The entry's value in its enum, any; nothing is added for
   *        one below `0` or from `Count` up.
   * @param seconds The time, in seconds, from `0` up.
   */
  void Add(int entry, double seconds) {
    if (Known(entry)) {
      prvsly::At(std::span{m_Seconds}, static_cast<std::size_t>(entry)) += seconds;
      prvsly::At(std::span{m_Totals}, static_cast<std::size_t>(entry)) += seconds;
    }
  }

  /**
   * @brief All the time added to an entry since the start, which `Take()`
   *        leaves as it is.
   * @param entry The entry's value in its enum, any.
   * @return The time, in seconds, from `0` up; `0` for an entry below `0` or
   *         from `Count` up.
   */
  [[nodiscard]] double Total(int entry) const {
    return Known(entry) ? prvsly::At(std::span{m_Totals}, static_cast<std::size_t>(entry)) : 0.0;
  }

  /**
   * @brief The time added to an entry since the last call, which starts it
   *        again from `0`.
   * @param entry The entry's value in its enum, any.
   * @return The time, in seconds, from `0` up; `0` for an entry below `0` or
   *         from `Count` up.
   */
  double Take(int entry) {
    if (!Known(entry)) {
      return 0.0;
    }
    double &seconds = prvsly::At(std::span{m_Seconds}, static_cast<std::size_t>(entry));
    const double taken = seconds;
    seconds = 0.0;
    return taken;
  }

  /**
   * @brief The log's word for an entry.
   * @param entry The entry's value in its enum, any.
   * @return The word; `""` for an entry below `0` or from `Count` up.
   */
  [[nodiscard]] const char *Name(int entry) const {
    return Known(entry) ? prvsly::At(std::span{m_Names}, static_cast<std::size_t>(entry)) : "";
  }

private:
  /**
   * @brief Whether a value is one of the enum's entries.
   * @param entry Any value of the enum's type.
   * @return `true` from `0` to `Count - 1`, `false` for the enum's count and
   *         anything outside.
   */
  [[nodiscard]] static constexpr bool Known(int entry) { return entry >= 0 && static_cast<std::size_t>(entry) < Count; }

  /// The log's word for each entry, in the enum's order, from the constructor.
  std::array<const char *, Count> m_Names;
  /// The time spent on each entry since it was last taken, in seconds, from
  /// `0` up; each starts at `0`.
  std::array<double, Count> m_Seconds{};
  /// All the time spent on each entry since the start, in seconds, from `0`
  /// up; each starts at `0`, and nothing takes it.
  std::array<double, Count> m_Totals{};
};

/// The time spent on each kind, with the log's word for each, in the order of
/// `enum prvsly_profile_kind`: `"frames"`, `"network"`, `"sound"`, `"files"`,
/// `"disk"` and `"sleeping"`. The report in
/// `emulator/previous/machine/front_end.cpp` writes each word before its
/// share. Only the emulator's thread touches it.
Sums<kKinds> s_Kinds{{"frames", "network", "sound", "files", "disk", "sleeping"}};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the emulator's one profile, see above

/// The time spent on each part of showing the frames, with the log's word for
/// each, in the order of `enum prvsly_frame_part`: `"copy"`, `"overlay"`,
/// `"capture"`, `"tasks"`, `"log"` and `"picture"`. Only the emulator's
/// thread touches it.
Sums<kParts> s_Parts{{"copy", "overlay", "capture", "tasks", "log", "picture"}};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the emulator's one profile, see above

}  // namespace

extern "C" {

void prvsly_profile_add(enum prvsly_profile_kind kind, double seconds) { s_Kinds.Add(kind, seconds); }

double prvsly_profile_take(enum prvsly_profile_kind kind) { return s_Kinds.Take(kind); }

double prvsly_profile_total(enum prvsly_profile_kind kind) { return s_Kinds.Total(kind); }

const char *prvsly_profile_name(enum prvsly_profile_kind kind) { return s_Kinds.Name(kind); }

void prvsly_frame_part_add(enum prvsly_frame_part part, double seconds) { s_Parts.Add(part, seconds); }

double prvsly_frame_part_take(enum prvsly_frame_part part) { return s_Parts.Take(part); }

const char *prvsly_frame_part_name(enum prvsly_frame_part part) { return s_Parts.Name(part); }

}  // extern "C"
