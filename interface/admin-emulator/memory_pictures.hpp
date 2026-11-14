/**
 * @file memory_pictures.hpp
 * @brief A place for the kept pictures in memory, for tests and the desktop admin.
 *
 * It names a picture for the time it is set to, which a test sets and the
 * desktop admin leaves at its start, and can be told to refuse what it is
 * given, as a full card would.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_EMULATOR_MEMORY_PICTURES_HPP_
#define PRVSLY_INTERFACE_ADMIN_EMULATOR_MEMORY_PICTURES_HPP_

#include "interface/admin-emulator/pictures.hpp"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace prvsly::admin {

/** @brief Kept pictures in memory. */
class MemoryPictures final : public PictureStore {
public:
  /// The files by name, with a comparator that reads a `std::string_view` key without allocating a `std::string`.
  using FileMap = std::map<std::string, std::vector<std::uint8_t>, std::less<>>;
  /**
   * @brief Keeps a picture under `KeptName()` for the time `SetTime()` set.
   * @param png The picture's file.
   * @return The name; none after `SetFull()`.
   */
  [[nodiscard]] std::optional<std::array<char, kKeptNameBytes>> Keep(std::span<const std::uint8_t> png) override {
    if (m_bFull) {
      return std::nullopt;
    }
    const std::array<char, kKeptNameBytes> name = KeptName(m_Time);
    m_Files[std::string(name.begin(), name.end())] = std::vector<std::uint8_t>(png.begin(), png.end());
    if (m_bRecording) {
      m_History.emplace_back(png.begin(), png.end());
    }
    return name;
  }

  /**
   * @brief A kept file as a body of its own, which holds a copy of its bytes.
   * @param name Its name.
   * @return The body, lent until its connection gives it back; `kAbsent` for a name nothing is kept under; `kBusy` if every body is lent or its buffer cannot be allocated.
   */
  [[nodiscard]] OpenedBody Open(std::string_view name) override {
    const auto found = m_Files.find(name);
    if (found == m_Files.end()) {
      return {.body = nullptr, .outcome = BodyOpen::kAbsent};
    }
    Bodies::Lease *lease = m_Bodies.Take();
    if (lease == nullptr) {
      return {.body = nullptr, .outcome = BodyOpen::kBusy};
    }
    if (!lease->Held().Assign(found->second)) {
      lease->Release();
      return {.body = nullptr, .outcome = BodyOpen::kBusy};
    }
    return {.body = lease, .outcome = BodyOpen::kOpened};
  }

  /**
   * @brief Takes a kept file away.
   * @param name Its name.
   * @return `true` if a file of that name was kept.
   */
  bool Remove(std::string_view name) override { return m_Files.erase(std::string(name)) == 1; }

  /** @brief Sets the time the next picture is named for. @param time The time. */
  void SetTime(const CardTime &time) { m_Time = time; }

  /** @brief Makes every keeping fail, as on a full card. @param full `true` for a place that keeps nothing. */
  void SetFull(bool full) { m_bFull = full; }

  /**
   * @brief Puts a file in place, whatever its name, as somebody copying it onto the card would.
   * @param name Its name.
   * @param bytes Its bytes.
   */
  void Put(std::string_view name, std::span<const std::uint8_t> bytes) { m_Files[std::string(name)] = std::vector<std::uint8_t>(bytes.begin(), bytes.end()); }

  /**
   * @brief The files kept, by name.
   * @return Every name with its bytes.
   */
  [[nodiscard]] const FileMap &Files() const { return m_Files; }

  /** @brief Records every picture kept from now on in `History()`, for a test; the desktop admin never calls it, so its memory does not grow with each picture. */
  void RecordHistory() { m_bRecording = true; }

  /**
   * @brief Every picture kept since `RecordHistory()`, in the order it was kept, also those a later one of the same name replaced.
   * @return The pictures' bytes; none at the start and without `RecordHistory()`.
   */
  [[nodiscard]] const std::vector<std::vector<std::uint8_t>> &History() const { return m_History; }

private:
  /// The bodies the store lends, one per connection the admin keeps.
  using Bodies = BodyLeases<HeldBytesBody, kBodiesPerConnection>;

  FileMap m_Files{};  ///< The files, by name; none at the start.
  std::vector<std::vector<std::uint8_t>> m_History{};          ///< Every picture `Keep()` kept since `RecordHistory()`, in order; none at the start.
  bool m_bRecording = false;                                   ///< Whether `Keep()` adds to `m_History`; `false` at the start.
  Bodies m_Bodies{};                                           ///< The bodies lent to answers; none lent at the start.
  CardTime m_Time{};                                         ///< The time pictures are named for; year `0`, unknown, at the start.
  bool m_bFull = false;                                      ///< Whether keeping fails; `false` at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_EMULATOR_MEMORY_PICTURES_HPP_
