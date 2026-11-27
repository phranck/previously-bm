/**
 * @file card_software_store.cpp
 * @brief The software catalog's file of changes and covers on the card: see `card_software_store.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin-software/card_software_store.hpp"

#include "boards/raspberry-pi/storage/card.hpp"
#include "boards/raspberry-pi/storage/replaced_file.hpp"
#include "core/text/span_writer.hpp"
#include "interface/admin-software/software_catalog.hpp"
#include "interface/admin-software/software_covers.hpp"

#include <array>
#include <vector>

namespace prvsly {

namespace {

constexpr char kSeparator = '/';  ///< What separates the folders of a path on the card.

/** @brief A path on the card, with room for the longest. */
using CardPath = std::array<char, card::kPathBytes>;

/**
 * @brief The path of a kept cover on the card.
 * @param name What it is kept as.
 * @param out Where the path goes.
 * @return `kCardCoversFolder`, a `/` and the name; empty if it does not fit, or for an empty name.
 */
std::string_view CoverPath(std::string_view name, CardPath &out) {
  if (name.empty()) {
    return {};
  }
  SpanWriter path(out);
  path.Append(kCardCoversFolder);
  path.Append(std::string_view(&kSeparator, 1));
  path.Append(name);
  return path.Failed() ? std::string_view{} : path.Written();
}

/** @brief Collects the names of the covers kept for one entry, as `card::List()` finds them. */
class CoversOf final : public card::ListVisitor {
public:
  /**
   * @brief A collector for one entry.
   * @param identifier The entry's identifier; it outlives the collector.
   */
  explicit CoversOf(std::string_view identifier) : m_Identifier(identifier) {}

  /**
   * @brief Takes a file whose name is a kept cover of the entry.
   * @param entry The file or folder found.
   * @return `true`, for the next entry.
   */
  bool Visit(const card::Entry &entry) override {
    const std::string_view name(entry.name.data());
    if (!entry.folder && admin::IsKeptCoverOf(m_Identifier, name)) {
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
  std::string_view m_Identifier;        ///< The entry's identifier.
  std::vector<std::string> m_Names{};   ///< The names found; none at the start.
};

}  // namespace

admin::ReadOutcome CardSoftwareStore::ReadCatalog(std::string &text) {
  std::vector<char> buffer(admin::kSoftwareFileBytesMax);
  const card::ReplacedRead read = card::ReadReplaced(kCardSoftwarePath, buffer);
  if (read.absent) {
    return admin::ReadOutcome::kAbsent;
  }
  if (!read.opened || read.truncated) {
    return admin::ReadOutcome::kFailed;
  }
  text.assign(buffer.data(), read.length);
  return admin::ReadOutcome::kFound;
}

bool CardSoftwareStore::ReplaceCatalog(std::string_view text) {
  if (text.size() > admin::kSoftwareFileBytesMax) {
    return false;
  }
  return card::WriteReplaced(kCardSoftwarePath, text);
}

std::optional<std::size_t> CardSoftwareStore::ReadCover(std::string_view name, std::span<std::uint8_t> bytes) {
  CardPath buffer{};
  const std::string_view path = CoverPath(name, buffer);
  card::File file;
  if (path.empty() || file.Open(path, card::Mode::Read) != card::Result::Ok) {
    return std::nullopt;
  }
  const std::span<char> into(reinterpret_cast<char *>(bytes.data()), bytes.size());  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the card reads bytes as char, and a byte is a byte
  std::size_t filled = 0;
  while (filled < into.size()) {
    std::size_t read = 0;
    if (file.Read(into.subspan(filled), read) != card::Result::Ok) {
      return std::nullopt;
    }
    if (read == 0) {
      break;
    }
    filled += read;
  }
  return filled;
}

void CardSoftwareStore::ForgetCovers(std::string_view identifier) {
  CoversOf covers(identifier);
  if (card::List(kCardCoversFolder, covers) != card::Result::Ok) {
    return;  // no folder holds no cover
  }
  // The names are collected first, since a folder is not changed while it is listed.
  for (const std::string &name : covers.Names()) {
    CardPath buffer{};
    const std::string_view path = CoverPath(name, buffer);
    if (!path.empty()) {
      static_cast<void>(card::Remove(path));  // a cover that stays is never served for another entry, since its name holds the identifier
    }
  }
}

}  // namespace prvsly
