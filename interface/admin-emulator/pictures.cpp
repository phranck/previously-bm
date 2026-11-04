/**
 * @file pictures.cpp
 * @brief The pictures of the screen the admin keeps: see `pictures.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-emulator/pictures.hpp"

#include "core/memory/span_at.hpp"
#include "core/text/any_case.hpp"

#include <algorithm>

namespace prvsly::admin {

namespace {

constexpr std::string_view kKeptStem = "Screen ";  ///< What a kept picture's name begins with.
constexpr char kDateSeparator = '-';               ///< Between the year, the month and the day.
constexpr char kDateTimeSeparator = ' ';           ///< Between the date and the time.
/// Between the hours, the minutes and the seconds: a period, which a file system takes where a colon is not worth arguing with.
constexpr char kTimeSeparator = '.';
constexpr std::size_t kYearDigits = 4;             ///< The digits of the year.
constexpr std::size_t kFieldDigits = 2;            ///< The digits of every other field.
constexpr unsigned kDecimal = 10;                  ///< The base the fields are written in.
constexpr char kFirstDigit = '0';                  ///< The digit for nothing.
constexpr char kPathSeparator = '/';               ///< What separates the folders of a path.
constexpr char kBackslash = '\\';                  ///< What FatFs takes as a separator as well.
constexpr char kColon = ':';                       ///< What names a volume in a FatFs path.
constexpr std::string_view kSelf = ".";            ///< The name a folder has for itself.
constexpr std::string_view kParent = "..";         ///< The name a folder has for its parent.
constexpr unsigned char kFirstPrintable = 0x20;    ///< Below it the control characters.
constexpr unsigned char kDelete = 0x7F;            ///< The control character above them.

/** @brief Writes the kept name, field by field. */
class NameWriter {
public:
  /** @brief A writer over a name. @param name Where the characters go, `kKeptNameBytes` of them. */
  explicit NameWriter(std::array<char, kKeptNameBytes> &name) : m_Name(name) {}

  /** @brief Writes text as it is. @param text The text. */
  void Text(std::string_view text) {
    for (const char letter : text) {
      Put(letter);
    }
  }

  /**
   * @brief Writes a number with a fixed count of digits, its last digits where it has more.
   * @tparam Digits How many digits: `kYearDigits` or `kFieldDigits`.
   * @param value The number.
   */
  template <std::size_t Digits>
  void Number(unsigned value) {
    const std::span<char> field = m_Name.subspan(m_nAt, Digits);
    for (std::size_t place = Digits; place > 0; --place) {
      At(field, place - 1) = static_cast<char>(kFirstDigit + (value % kDecimal));
      value /= kDecimal;
    }
    m_nAt += Digits;
  }

  /** @brief Writes one character. @param letter The character. */
  void Put(char letter) {
    At(m_Name, m_nAt) = letter;
    ++m_nAt;
  }

private:
  std::span<char> m_Name;  ///< The name being written.
  std::size_t m_nAt = 0;   ///< Where the next character goes; `0` at the start.
};

/**
 * @brief Whether a name holds something that is no part of a name in the pictures' folder.
 * @param name The name.
 * @return `true` for a `\`, a `:` or a control character.
 */
bool HoldsAForbiddenCharacter(std::string_view name) {
  return std::ranges::any_of(name, [](char letter) {
    const auto code = static_cast<unsigned char>(letter);
    return letter == kBackslash || letter == kColon || code < kFirstPrintable || code == kDelete;
  });
}

/**
 * @brief The kind of picture a name is.
 * @param name The name.
 * @return Its entry of `kPictureTypes`; none for a name that ends in no picture's suffix, or is nothing but one, which is a hidden file's name and no picture's, as Python's `PurePosixPath(".png").suffix` is empty.
 */
std::optional<PictureType> TypeOf(std::string_view name) {
  const auto found = std::ranges::find_if(kPictureTypes, [name](const PictureType &type) { return name.size() > type.suffix.size() && EndsAnyCase(name, type.suffix); });
  return found != kPictureTypes.end() ? std::optional<PictureType>(*found) : std::nullopt;
}

}  // namespace

std::array<char, kKeptNameBytes> KeptName(const CardTime &time) {
  std::array<char, kKeptNameBytes> name{};
  NameWriter writer(name);
  writer.Text(kKeptStem);
  writer.Number<kYearDigits>(time.year);
  writer.Put(kDateSeparator);
  writer.Number<kFieldDigits>(time.month);
  writer.Put(kDateSeparator);
  writer.Number<kFieldDigits>(time.day);
  writer.Put(kDateTimeSeparator);
  writer.Number<kFieldDigits>(time.hour);
  writer.Put(kTimeSeparator);
  writer.Number<kFieldDigits>(time.minute);
  writer.Put(kTimeSeparator);
  writer.Number<kFieldDigits>(time.second);
  writer.Text(kPictureTypes.front().suffix);
  return name;
}

std::optional<std::string_view> PictureNameOf(std::string_view asked) {
  const std::size_t separator = asked.rfind(kPathSeparator);
  const std::string_view name = separator == std::string_view::npos ? asked : asked.substr(separator + 1);
  if (name.empty() || name == kSelf || name == kParent || name.size() > kPictureNameBytesMax || HoldsAForbiddenCharacter(name) || !TypeOf(name)) {
    return std::nullopt;
  }
  return name;
}

std::string_view PictureContentType(std::string_view name) {
  const std::optional<PictureType> type = TypeOf(name);
  return type ? type->content_type : kPngType;
}

}  // namespace prvsly::admin
