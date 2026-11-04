/**
 * @file card_pictures.cpp
 * @brief The kept pictures of the screen on the Pi's card: see `card_pictures.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin-emulator/card_pictures.hpp"

#include "boards/raspberry-pi/storage/card.hpp"
#include "core/text/span_writer.hpp"

#include <ctime>

namespace prvsly {

namespace {

constexpr char kSeparator = '/';     ///< What separates the folders of a path on the card.
constexpr int kTmYearBase = 1900;    ///< The year `std::tm`'s `tm_year` counts from.
constexpr int kTmMonthBase = 1;      ///< What `std::tm`'s `tm_mon`, from `0`, lacks of a month from `1`.

/** @brief A path on the card, with room for the longest. */
using CardPath = std::array<char, card::kPathBytes>;

/**
 * @brief The path of a picture on the card.
 * @param name The picture's name.
 * @param out Where the path goes.
 * @return `kPicturesFolder`, a `/` and the name; empty if it does not fit, which no call on the card takes.
 */
std::string_view PicturePath(std::string_view name, CardPath &out) {
  SpanWriter path(out);
  path.Append(admin::kPicturesFolder);
  path.Append(std::string_view(&kSeparator, 1));
  path.Append(name);
  return path.Failed() ? std::string_view{} : path.Written();
}

/**
 * @brief The Pi's local time now, as the C library has it from the network's clock and the `timezone` setting.
 * @return The time; year `0`, unknown, if the C library cannot say.
 */
CardTime LocalTimeNow() {
  const std::time_t now = std::time(nullptr);
  std::tm local{};
  if (localtime_r(&now, &local) == nullptr) {
    return {};
  }
  return {.year = static_cast<std::uint16_t>(local.tm_year + kTmYearBase),
          .month = static_cast<std::uint8_t>(local.tm_mon + kTmMonthBase),
          .day = static_cast<std::uint8_t>(local.tm_mday),
          .hour = static_cast<std::uint8_t>(local.tm_hour),
          .minute = static_cast<std::uint8_t>(local.tm_min),
          .second = static_cast<std::uint8_t>(local.tm_sec)};
}

/**
 * @brief Makes the pictures' folder and the folder it is in, where they are not there.
 * @return `true` once both are there.
 */
bool MakePicturesFolder() {
  const std::string_view folder = admin::kPicturesFolder;
  const std::string_view parent = folder.substr(0, folder.rfind(kSeparator));
  return (parent.empty() || card::MakeFolder(parent) == card::Result::Ok) && card::MakeFolder(folder) == card::Result::Ok;
}

}  // namespace

std::optional<std::array<char, admin::kKeptNameBytes>> CardPictures::Keep(std::span<const std::uint8_t> png) {
  const std::array<char, admin::kKeptNameBytes> name = admin::KeptName(LocalTimeNow());
  CardPath buffer{};
  const std::string_view path = PicturePath(std::string_view(name.data(), name.size()), buffer);
  if (path.empty() || !MakePicturesFolder()) {
    return std::nullopt;
  }
  card::File file;
  const std::span<const char> bytes(reinterpret_cast<const char *>(png.data()), png.size());  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the card writes bytes as char, and a byte is a byte
  const bool written = file.Open(path, card::Mode::Write) == card::Result::Ok && file.Write(bytes) == card::Result::Ok;
  const bool closed = file.IsOpen() && file.Close() == card::Result::Ok;
  if (!written || !closed) {
    static_cast<void>(card::Remove(path));  // half a picture is no picture: what is left of it goes, and what cannot go is nothing more to be done about
    return std::nullopt;
  }
  return name;
}

admin::OpenedBody CardPictures::Open(std::string_view name) {
  CardPath buffer{};
  const std::string_view path = PicturePath(name, buffer);
  if (path.empty()) {
    return {.body = nullptr, .outcome = admin::BodyOpen::kAbsent};
  }
  Bodies::Lease *lease = m_Bodies.Take();
  if (lease == nullptr) {
    return {.body = nullptr, .outcome = admin::BodyOpen::kBusy};
  }
  if (!lease->Held().Open(path)) {
    lease->Release();  // no answer holds it, so the next request may take it
    return {.body = nullptr, .outcome = admin::BodyOpen::kAbsent};
  }
  return {.body = lease, .outcome = admin::BodyOpen::kOpened};
}

bool CardPictures::Remove(std::string_view name) {
  CardPath buffer{};
  const std::string_view path = PicturePath(name, buffer);
  card::Entry entry;
  return !path.empty() && card::Stat(path, &entry) == card::Result::Ok && !entry.folder && card::Remove(path) == card::Result::Ok;
}

}  // namespace prvsly
