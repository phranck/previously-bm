/**
 * @file start_guard.hpp
 * @brief Whether the kernel starts the HTTP admin: the `admin` setting and the start counter, and the counter's file text.
 *
 * The kernel counts every start of the admin in a file on the card. A start is
 * proven once the admin has run `kProofSeconds`, whether or not anybody asked
 * it anything, and the first request it gets opens a second span of
 * `kProofSeconds` that counts like a start (`StartProof`). A count at
 * `kStartsLimit` means the admin took the kernel down at its last starts or at
 * their first requests, and the kernel then starts without it, so the emulator
 * runs again. The admin is the Pi's only web server, so it is never off for good:
 * every restart and switching off of the Pi that Previously does itself, which
 * the admin, the Control Board, the kiosk or the power button asks for, clears the
 * count first (`Power()` in `emulator/previous/machine/requests.cpp`), and a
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

/// The spans without proof, starts and first requests, after which the kernel leaves the admin off: `2`. Two starts that did not last `kProofSeconds` each are what two restarts by the power plug make before the admin has run that long.
inline constexpr unsigned kStartsLimit = 2;

/// The count after the admin proved itself: `0`.
inline constexpr unsigned kStartsAfterProof = 0;

/// The seconds a span lasts before it is proven: `300`. A start's span begins as the admin starts, a first request's as the admin sees it (`StartProof`).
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
 * The Control Board's Administration panel shows such an admin as its web UI switched off,
 * which switching on sets free (`interface/f12/menu_settings.hpp`).
 *
 * @param setting_on The `admin` setting (`PRVSLY_SETTING_ADMIN`): `true` for on, `false` for off, which is its default.
 * @param starts The count of the last starts without proof, from `StartsRead()`, any.
 * @return `true` if the setting is on and @p starts is at `kStartsLimit` or above, so `StartAdmin()` leaves the admin off; `false` otherwise.
 */
[[nodiscard]] bool HeldOffByStarts(bool setting_on, unsigned starts);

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
 * @brief Writes a count to the count's file, as `StartsText()` puts it.
 * @param file The count's file.
 * @param starts The count, any.
 * @return `true` once the file holds the count; `false` if it could not be written.
 */
[[nodiscard]] bool WriteStarts(StartsFile &file, unsigned starts);

/**
 * @brief Sets the admin free again: writes `starts=` and `kStartsAfterProof`, `0`, to the count's file.
 *
 * The one function that writes that count. `StartProof` calls it as a span
 * is proven, a boot with the admin left off once `OffBootProven()`
 * (`AdminOffTask`), and, through `prvsly_admin_reset_starts()` in
 * `boards/raspberry-pi/admin/starts_file.cpp`, the emulator before every
 * restart and switching off of the Pi (`Power()` in
 * `emulator/previous/machine/requests.cpp`), since that ends the boot cleanly,
 * and the Control Board as it closes after its Administration panel turned the web
 * UI on, so the next start brings an admin back that the counter kept off.
 *
 * @param file The count's file; on the Pi `CardStartsFile` in `boards/raspberry-pi/admin/starts_file.hpp`.
 * @return `true` once the file holds the count of none; `false` if it could not be written.
 */
[[nodiscard]] bool ResetAdminStarts(StartsFile &file);

/** @brief What a step of `StartProof` did. */
enum class SpanStep {
  kNothing,          ///< No span ended at this step.
  kStartProven,      ///< The start's span ended without a request, and the count went back to `kStartsAfterProof`.
  kRequestProven,    ///< The first request's span ended, which proves the start as well, and the count went back to `kStartsAfterProof`.
  kCountNotWritten,  ///< A span ended, and the card refused its count.
};

/**
 * @brief The spans of one run of the admin, and the count each writes as it opens or is proven.
 *
 * The kernel has written the count it read plus one before the admin starts
 * (`StartsAfterStart()`), so the start's span is open from the first moment.
 * The span is proven once the admin has run `kProofSeconds`, and the count goes
 * back to `kStartsAfterProof`, whether or not anybody asked the admin anything.
 * The first request opens a second span: if it arrives after the start's span
 * is proven, the count read at the start plus one is written as it arrives,
 * before it is answered, so an admin that takes the kernel down at its first
 * request counts like one that takes it down at its start. If it arrives
 * during the start's span, that span's count stands for both, and the start's
 * span is proven only once the request's has run `kProofSeconds` as well.
 * Either way the count goes back to `kStartsAfterProof` once the request's span
 * is over. Later requests open nothing.
 */
class StartProof {
public:
  /**
   * @brief The spans of a run that has just started.
   * @param file The count's file; it outlives the spans.
   * @param starts_read The count the kernel read as it started the admin (`StartsRead()`), below `kStartsLimit`.
   */
  StartProof(StartsFile &file, unsigned starts_read) : m_pFile(&file), m_nStartsRead(starts_read) {}

  /**
   * @brief Tells the spans that a request has arrived, before it is answered; the frame calls it for every request (`Frame::Handle()`).
   * @return `false` if the count the first request writes could not be written; `true` otherwise, also when nothing was to be written.
   */
  [[nodiscard]] bool Arrives();

  /**
   * @brief Tells the spans the time, at every step of the admin; the span of a first request begins at the first step after it arrived.
   * @param seconds_up How many seconds the admin has run, from `0` up.
   * @return Which span ended at this step, `SpanStep::kNothing` if none did, and `SpanStep::kCountNotWritten` if the card refused its count. A span counts as proven either way, since a count that stays is only what a restart leaves anyway.
   */
  [[nodiscard]] SpanStep Step(double seconds_up);

private:
  StartsFile *m_pFile;                    ///< The count's file, from the constructor; never null.
  unsigned m_nStartsRead;                 ///< The count the kernel read at this start, from the constructor.
  bool m_bStartProven = false;            ///< Whether the start's span is proven; `false` at the start.
  bool m_bRequested = false;              ///< Whether a request has arrived; `false` at the start.
  std::optional<double> m_RequestSince;   ///< When the first request's span began, in `Step()`'s seconds; none until the first step after the first request.
  bool m_bRequestProven = false;          ///< Whether the first request's span is proven; `false` at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_START_GUARD_HPP_
