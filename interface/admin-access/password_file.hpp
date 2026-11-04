/**
 * @file password_file.hpp
 * @brief Where the admin's password line is kept.
 *
 * The device keeps it on the card, a test keeps it in memory. `Password`
 * reads it through this on every check, so removing the file unclaims the
 * machine at once, with no restart.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_ACCESS_PASSWORD_FILE_HPP_
#define PRVSLY_INTERFACE_ADMIN_ACCESS_PASSWORD_FILE_HPP_

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::admin {

/// Whether there is a password file, and whether it could be read.
enum class FileState : std::uint8_t {
  kAbsent,      ///< There is no file; the default. The machine is unclaimed.
  kUnreadable,  ///< There is a file and reading it failed. The machine is locked.
  kPresent,     ///< There is a file and `FileRead::length` bytes of it were read.
};

/** @brief What reading the password file found. */
struct FileRead {
  FileState state = FileState::kAbsent;  ///< What was found; `kAbsent` by default.
  std::size_t length = 0;                ///< For `kPresent`: the bytes read into the buffer, from `0` to its size; `0` by default and otherwise.
};

/** @brief The place the password line lives. */
class PasswordFile {
public:
  PasswordFile() = default;
  PasswordFile(const PasswordFile &) = delete;
  PasswordFile &operator=(const PasswordFile &) = delete;
  PasswordFile(PasswordFile &&) = delete;
  PasswordFile &operator=(PasswordFile &&) = delete;
  virtual ~PasswordFile() = default;

  /**
   * @brief Reads the file.
   * @param line Where the bytes go; a file longer than this is read as far as it holds.
   * @return Whether there is a file, and how many bytes of it are in @p line.
   */
  [[nodiscard]] virtual FileRead Read(std::span<char> line) = 0;

  /**
   * @brief Replaces the file with a line.
   *
   * After a power cut during the call, the file is the old line or the new one,
   * never none, since a machine without a file is unclaimed and takes a
   * password from anybody.
   *
   * @param line The new content, no line end needed.
   * @return `true` if the new line is the file; `false` if not, and then the old file is unchanged.
   */
  [[nodiscard]] virtual bool Replace(std::string_view line) = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_ACCESS_PASSWORD_FILE_HPP_
