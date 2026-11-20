/**
 * @file start_guard.hpp
 * @brief Whether the kernel starts the HTTP admin: the `admin` setting and the start counter, and the counter's file text.
 *
 * The kernel counts every start of the admin in a file on the card, and the
 * admin resets the count once it has proven itself (`kProofSeconds` up, after
 * an answer). A count at `kStartsLimit` means the admin took the kernel down at
 * its last starts, and the kernel then starts without it, so the emulator runs
 * again. The admin is the Pi's only web server, so it is never off for good: a
 * restart the admin asks for clears the count first (`Frame::Power()`), and a
 * boot with the admin left off clears it once it has run `kProofSeconds`
 * (`OffBootProven()`). The decision and the file's text are pure, so
 * `start_guard_test.cpp` tests them on the host; reading and writing the file
 * is the board's (`boards/raspberry-pi/admin/`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_START_GUARD_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_START_GUARD_HPP_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::admin {

/// The starts without proof after which the kernel leaves the admin off: `2`. Two starts that did not last `kProofSeconds` each are what two restarts by the power plug make.
inline constexpr unsigned kStartsLimit = 2;

/// The count after the admin proved itself: `0`.
inline constexpr unsigned kStartsAfterProof = 0;

/// The seconds the admin runs, after it answered a request, before it resets the count: `300`.
inline constexpr double kProofSeconds = 300.0;

/// The bytes a count's file text takes at most: `32`, the key, the largest `unsigned` and a line end.
inline constexpr std::size_t kStartsTextBytesMax = 32;

/// The key of the count in its file: `"starts"`; the file holds `starts=N` and a line end.
inline constexpr std::string_view kStartsKey = "starts";

/**
 * @brief Whether the kernel starts the admin.
 * @param setting_on The `admin` setting (`PRVSLY_SETTING_ADMIN`): `true` for on, which is its default (`PRVSLY_SETTING_ADMIN_DEFAULT`), `false` for off.
 * @param starts The count of the last starts without proof, from `StartsRead()`, any.
 * @return `true` if the setting is on and @p starts is below `kStartsLimit`.
 */
[[nodiscard]] bool StartAdmin(bool setting_on, unsigned starts);

/**
 * @brief Whether the count, and not the setting, keeps the admin off.
 *
 * The F12 menu's Administration panel shows such an admin as its web UI switched off,
 * which switching on sets free (`interface/f12/menu_settings.hpp`).
 *
 * @param setting_on The `admin` setting (`PRVSLY_SETTING_ADMIN`): `true` for on, `false` for off, which is its default.
 * @param starts The count of the last starts without proof, from `StartsRead()`, any.
 * @return `true` if the setting is on and @p starts is at `kStartsLimit` or above, so `StartAdmin()` leaves the admin off; `false` otherwise.
 */
[[nodiscard]] bool HeldOffByStarts(bool setting_on, unsigned starts);

/**
 * @brief Whether the admin has proven itself, so the count goes back to `kStartsAfterProof`.
 * @param answered How many requests the admin has answered since it started, from `0` up.
 * @param seconds_up How many seconds it has run, from `0` up.
 * @return `true` once at least one request was answered and @p seconds_up reached `kProofSeconds`.
 */
[[nodiscard]] bool ProofReached(std::uint64_t answered, double seconds_up);

/**
 * @brief Whether a boot with the admin left off has proven the Pi starts, so the count goes back to `kStartsAfterProof` and the next boot starts the admin again.
 *
 * The admin must never stay off for good: a Pi whose admin was left off
 * still starts, and once it has run `kProofSeconds` the count is cleared
 * (`ResetAdminStarts()`), the admin's own answers being no part of it.
 *
 * @param seconds_up How many seconds the Pi has run at this boot, from `0` up.
 * @return `true` once @p seconds_up reached `kProofSeconds`.
 */
[[nodiscard]] bool OffBootProven(double seconds_up);

/**
 * @brief The count to write when the admin starts.
 * @param starts The count read, any.
 * @return @p starts plus one, and the largest `unsigned` if that is where it already is.
 */
[[nodiscard]] unsigned StartsAfterStart(unsigned starts);

/**
 * @brief The count a file's text holds.
 * @param text The file's whole text, or `std::nullopt` if there is no file. A text reads if, after blanks and line ends around it, it is `starts=` and decimal digits that make an `unsigned`.
 * @return `0` without a file, as on a Pi that never started the admin; the count the text holds; or `kStartsLimit` for a text that does not read, so a damaged file keeps the admin off for that boot, which clears it once it has run `kProofSeconds`.
 */
[[nodiscard]] unsigned StartsRead(std::optional<std::string_view> text);

/**
 * @brief The text of the count's file.
 * @param starts The count, any.
 * @param out Where it goes; `kStartsTextBytesMax` bytes always fit it.
 * @return `starts=` and the count in decimal and a line end, a prefix of @p out; empty if @p out is too small.
 */
[[nodiscard]] std::string_view StartsText(unsigned starts, std::span<char> out);

/** @brief The file the count is kept in, as the reset writes it. */
class StartsFile {
public:
  StartsFile() = default;
  StartsFile(const StartsFile &) = delete;
  StartsFile &operator=(const StartsFile &) = delete;
  StartsFile(StartsFile &&) = delete;
  StartsFile &operator=(StartsFile &&) = delete;
  virtual ~StartsFile() = default;

  /**
   * @brief Replaces the file's text whole.
   * @param text The new text.
   * @return `true` once the file holds it; `false` if it could not be written, and then the old text stays.
   */
  [[nodiscard]] virtual bool Replace(std::string_view text) = 0;
};

/**
 * @brief Sets the admin free again: writes `starts=` and `kStartsAfterProof`, `0`, to the count's file.
 *
 * The one function that writes that count. The admin calls it once it has
 * proven itself (`AdminTask::Run()` in `boards/raspberry-pi/admin/admin_task.cpp`),
 * the frame before every restart the admin asks for (`Frame::Power()`), since
 * that ends the boot cleanly, a boot with the admin left off once
 * `OffBootProven()` (`AdminOffTask`), and the F12 menu as it closes after its
 * Administration panel turned the web UI on (`prvsly_admin_reset_starts()` in
 * `boards/raspberry-pi/admin/starts_file.cpp`), so the next start brings an
 * admin back that the counter kept off.
 *
 * @param file The count's file; on the Pi `CardStartsFile` in `boards/raspberry-pi/admin/starts_file.hpp`.
 * @return `true` once the file holds the count of none; `false` if it could not be written.
 */
[[nodiscard]] bool ResetAdminStarts(StartsFile &file);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_START_GUARD_HPP_
