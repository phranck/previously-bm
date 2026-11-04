/**
 * @file pictures.hpp
 * @brief The pictures of the screen the admin keeps: where they are, what they are called, which names a request may ask for, and the place that holds them.
 *
 * Every picture `GET /api/screen` takes is kept as well as sent, because a
 * screenshot is a document, in the folder the File Viewer shows as
 * `/Documents/Pictures`, as `Screen YYYY-MM-DD HH.MM.SS.png` for the moment
 * it was taken in local time, which sorts the way it reads. `GET /api/picture`
 * sends one back and `POST /api/picture/delete` takes one away, each by name
 * and by nothing else: a name is read as a name and never as a way to a
 * file, and only a picture is sent or deleted. The Python service's
 * `files.py` and `grab.py` do the same.
 *
 * The Pi keeps them on its card (`boards/raspberry-pi/admin-emulator/`), a
 * test and the desktop admin in memory (`memory_pictures.hpp`). Pure, so
 * `pictures_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_EMULATOR_PICTURES_HPP_
#define PRVSLY_INTERFACE_ADMIN_EMULATOR_PICTURES_HPP_

#include "core/storage/fat_stamp.hpp"
#include "interface/admin-frame/body_leases.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::admin {

/// Where the pictures are kept, from the root of the place that holds them: `"/Documents/Pictures"`, the path the File Viewer shows them under, so what is on the screen says where the file is.
inline constexpr std::string_view kPicturesFolder = "/Documents/Pictures";

/// The longest name a request may ask for: `255` characters, the most a long file name on FAT has.
inline constexpr std::size_t kPictureNameBytesMax = 255;

/// The bytes a kept picture's name takes: `30`, as in `Screen 2026-11-02 08.05.09.png`.
inline constexpr std::size_t kKeptNameBytes = 30;

/// The content type of a picture taken of the screen: `"image/png"`.
inline constexpr std::string_view kPngType = "image/png";

/** @brief A kind of picture, by the suffix of its name. */
struct PictureType {
  std::string_view suffix{};        ///< The suffix in small letters, with its dot, such as `".png"`; empty by default.
  std::string_view content_type{};  ///< What a browser is told it is, such as `"image/png"`; empty by default.
};

/// The pictures Preview opens, which are the only files the admin sends or deletes: PNG, TIFF, JPEG and GIF, by the suffixes Python's `files.PICTURE_SUFFIXES` names, with the types its `mimetypes` gives them.
inline constexpr std::array<PictureType, 6> kPictureTypes{{
    {.suffix = ".png", .content_type = kPngType},
    {.suffix = ".tiff", .content_type = "image/tiff"},
    {.suffix = ".tif", .content_type = "image/tiff"},
    {.suffix = ".jpg", .content_type = "image/jpeg"},
    {.suffix = ".jpeg", .content_type = "image/jpeg"},
    {.suffix = ".gif", .content_type = "image/gif"},
}};

/**
 * @brief The name a picture taken at a moment is kept under.
 * @param time The moment, in local time; each field is written as it is, two digits each and four for the year.
 * @return `Screen YYYY-MM-DD HH.MM.SS.png`, `kKeptNameBytes` characters; the fields are cut to their digits, so a year past `9999` keeps its last four.
 */
[[nodiscard]] std::array<char, kKeptNameBytes> KeptName(const CardTime &time);

/**
 * @brief The picture a request names, as a name in the pictures' folder.
 *
 * Everything up to the last `/` is thrown away, so `../../etc/passwd` asks
 * for `passwd` in the folder, which is no picture.
 *
 * @param asked What the request named, its escapes already undone.
 * @return The name; none if it is empty, `.` or `..`, longer than `kPictureNameBytesMax`, holds a `\`, a `:` or a control character, or does not end in one of `kPictureTypes`' suffixes in any case.
 */
[[nodiscard]] std::optional<std::string_view> PictureNameOf(std::string_view asked);

/**
 * @brief What a browser is told a picture is.
 * @param name The picture's name, as `PictureNameOf()` gives it.
 * @return The content type of its suffix in `kPictureTypes`; `kPngType` for any other name.
 */
[[nodiscard]] std::string_view PictureContentType(std::string_view name);

/** @brief The place that holds the kept pictures. */
class PictureStore {
public:
  PictureStore() = default;
  PictureStore(const PictureStore &) = delete;
  PictureStore &operator=(const PictureStore &) = delete;
  PictureStore(PictureStore &&) = delete;
  PictureStore &operator=(PictureStore &&) = delete;
  virtual ~PictureStore() = default;

  /**
   * @brief Keeps a picture taken now, under its `KeptName()` for the time now, replacing one of that name.
   * @param png The picture's file.
   * @return The name it was kept under; none if it could not be kept, which does not change what the browser is sent.
   */
  [[nodiscard]] virtual std::optional<std::array<char, kKeptNameBytes>> Keep(std::span<const std::uint8_t> png) = 0;

  /**
   * @brief A kept picture as the body of an answer, in a body of its own that no other answer is given while its connection reads it.
   * @param name Its name, as `PictureNameOf()` gives it.
   * @return The body, lent until its connection gives it back (`BodyLeases`); `kAbsent` if no file of that name is there; `kBusy` if every body the store lends is still being sent.
   */
  [[nodiscard]] virtual OpenedBody Open(std::string_view name) = 0;

  /**
   * @brief Takes a kept picture away.
   * @param name Its name, as `PictureNameOf()` gives it.
   * @return `true` if a file of that name was there and has gone.
   */
  virtual bool Remove(std::string_view name) = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_EMULATOR_PICTURES_HPP_
