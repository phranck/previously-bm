/**
 * @file card_disc_store.cpp
 * @brief The Discs folder on the card: see `card_disc_store.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin-software/card_disc_store.hpp"

#include "core/text/text_line.hpp"
#include "interface/admin-disks/card_layout.hpp"

#include <string>
#include <vector>

namespace prvsly {

namespace {

/// The bytes of a KB as `card::Space` counts them: `1024`.
constexpr std::uint64_t kBytesPerKb = 1024;

/**
 * @brief The path of a file in the Discs folder.
 * @param name Its name.
 * @return `admin::kDiscsPath`, a `/` and the name; none for an empty name, or one too long for a path.
 */
std::optional<TextLine> DiscPath(std::string_view name) {
  if (name.empty()) {
    return std::nullopt;
  }
  return admin::PathIn(admin::kDiscsPath, name);
}

/** @brief Collects the names in the Discs folder that end in a suffix, as `card::List()` finds them. */
class EndingIn final : public card::ListVisitor {
public:
  /**
   * @brief A collector for one suffix.
   * @param suffix The suffix; it outlives the collector.
   */
  explicit EndingIn(std::string_view suffix) : m_Suffix(suffix) {}

  /**
   * @brief Takes a file whose name ends in the suffix.
   * @param entry The file or folder found.
   * @return `true`, for the next entry.
   */
  bool Visit(const card::Entry &entry) override {
    const std::string_view name(entry.name.data());
    if (!entry.folder && name.ends_with(m_Suffix)) {
      m_Names.emplace_back(name);
    }
    return true;
  }

  /**
   * @brief The names collected.
   * @return Them, in the order the card holds them; none at the start.
   */
  [[nodiscard]] const std::vector<std::string> &Names() const { return m_Names; }

private:
  std::string_view m_Suffix;           ///< The suffix.
  std::vector<std::string> m_Names{};  ///< The names found; none at the start.
};

}  // namespace

bool CardDiscStore::Has(std::string_view name) {
  const std::optional<TextLine> path = DiscPath(name);
  card::Entry entry{};
  return path && card::Stat(path->View(), &entry) == card::Result::Ok && !entry.folder;
}

std::optional<std::uint64_t> CardDiscStore::Room() {
  card::Space space{};
  if (card::FreeSpace(space) != card::Result::Ok) {
    return std::nullopt;
  }
  return space.free_kb * kBytesPerKb;
}

bool CardDiscStore::Begin(std::string_view name) {
  const std::optional<TextLine> path = DiscPath(name);
  if (!path || card::MakeFolder(admin::kDisksPath) != card::Result::Ok || card::MakeFolder(admin::kDiscsPath) != card::Result::Ok) {
    return false;
  }
  return m_File.Open(path->View(), card::Mode::Write) == card::Result::Ok;
}

bool CardDiscStore::Write(std::span<const std::uint8_t> bytes) {
  const std::span<const char> written(reinterpret_cast<const char *>(bytes.data()), bytes.size());  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the card writes bytes as char, and a byte is a byte
  return m_File.Write(written) == card::Result::Ok;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters): the signature is admin::DiscStore::Keep()'s.
bool CardDiscStore::Keep(std::string_view written, std::string_view kept) {
  const std::optional<TextLine> from = DiscPath(written);
  const std::optional<TextLine> to = DiscPath(kept);
  const bool closed = m_File.IsOpen() && m_File.Close() == card::Result::Ok;
  if (!closed || !from || !to) {
    Drop(written);
    return false;
  }
  // `card::Rename()` refuses a name that is taken, so a file of the final name goes first.
  const card::Result removed = card::Remove(to->View());
  if ((removed != card::Result::Ok && removed != card::Result::NotFound) || card::Rename(from->View(), to->View()) != card::Result::Ok) {
    Drop(written);
    return false;
  }
  return true;
}

void CardDiscStore::Drop(std::string_view written) {
  if (m_File.IsOpen()) {
    static_cast<void>(m_File.Close());  // the file goes whatever its close says
  }
  const std::optional<TextLine> path = DiscPath(written);
  if (path) {
    static_cast<void>(card::Remove(path->View()));  // a file that stays ends in `.part`, which no slot offers, and the next start clears it
  }
}

void CardDiscStore::ClearEnding(std::string_view suffix) {
  EndingIn found(suffix);
  if (card::List(admin::kDiscsPath, found) != card::Result::Ok) {
    return;  // no folder holds no file
  }
  // The names are collected first, since a folder is not changed while it is listed.
  for (const std::string &name : found.Names()) {
    const std::optional<TextLine> path = DiscPath(name);
    if (path) {
      static_cast<void>(card::Remove(path->View()));  // a file the card will not delete stays, and the next start tries again
    }
  }
}

admin::DiscRemoval CardDiscStore::Remove(std::string_view name) {
  const std::optional<TextLine> path = DiscPath(name);
  if (!path) {
    return admin::DiscRemoval::kFailed;
  }
  const card::Result removed = card::Remove(path->View());
  if (removed == card::Result::Ok) {
    return admin::DiscRemoval::kRemoved;
  }
  return removed == card::Result::NotFound ? admin::DiscRemoval::kAbsent : admin::DiscRemoval::kFailed;
}

}  // namespace prvsly
