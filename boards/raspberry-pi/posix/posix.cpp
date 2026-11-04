/**
 * @file posix.cpp
 * @brief The C library functions Previous calls that newlib for Circle
 *        lacks, and `stat()` of the card's root.
 *
 * Previous's `timing.c` sets the NeXT's clock with `timegm()`. SLiRP and
 * Previous's NFS server (`src/slirp/misc.c`, `rpc/rpc.c` and `rpc/vfs.c`)
 * call `access()`, `chmod()`, `chown()`, `getuid()`, `execvp()`,
 * `lutimes()` and `inet_ntoa()`. The card knows no owners and no
 * permissions, and Circle runs no programs, so the calls that would change
 * those fail with `ENOSYS`, as they do on a system that lacks them;
 * `getuid()` answers `0`, the one user there is.
 *
 * FatFs's `f_stat()` refuses a volume's root (`FR_INVALID_NAME`, Circle's
 * `addon/fatfs/ff.c`), and Previous's NFS server shares the card's root
 * (`szNFSPathName0` in `previous.cfg` is `"/"`): `rpc.c` cancels the share
 * when `access()`, and with it `stat()`, fails for it. So the kernel is
 * linked with `--wrap=stat` (`scripts/build/kernel.mk`), which sends every
 * call of `stat()` here first, and the root is answered as a folder.
 *
 * Only the Pi builds this file: the host's C library has all of these.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/posix/posix.h"

#include "core/calendar/utc_seconds.hpp"
#include "core/storage/fat_stamp.hpp"
#include "core/text/copy_text.hpp"
#include "core/text/text_line.hpp"

#include <sys/socket.h>  // before <arpa/inet.h>, which names socklen_t without including it
#include <arpa/inet.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string_view>

namespace {

/// What a call that fails returns, with `errno` set: `-1`, as POSIX has it.
constexpr int kFailed = -1;
/// The user `getuid()` names: `0`, root, as the card has no others.
constexpr uid_t kOnlyUser = 0;
/// The bytes of the longest address `inet_ntoa()` writes:
/// `"255.255.255.255"`, `15` characters, and its NUL, `16`.
constexpr std::size_t kAddressTextBytes = 16;
/// What the card's root's mode says, as `__wrap_stat()` gives it: a folder
/// (`S_IFDIR`) anyone may read, write and enter (`0777`), so Previous's NFS
/// server shares it.
constexpr mode_t kRootMode = S_IFDIR | S_IRWXU | S_IRWXG | S_IRWXO;

}  // namespace

extern "C" {

/**
 * @brief The C library's `stat()`, which `--wrap=stat` names so.
 * @param path The path, as the caller gave it.
 * @param status Where the file's status goes.
 * @return `0`, or `-1` with `errno` set.
 */
int __real_stat(const char *path, struct stat *status);  // NOLINT(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp): the linker's --wrap names it

time_t timegm(struct tm *time) {
  if (time == nullptr) {
    errno = EINVAL;
    return static_cast<time_t>(kFailed);
  }
  const std::optional<std::int64_t> seconds = prvsly::UtcSeconds(*time);
  if (!seconds.has_value()) {
    errno = EOVERFLOW;
    return static_cast<time_t>(kFailed);
  }
  return static_cast<time_t>(*seconds);
}

/**
 * @brief Whether a file or folder exists; every one on the card can be read
 *        and written, so the mode asked for is not looked at.
 * @param path The path, the card's root too.
 * @return `0` if it exists, or `-1` with `stat()`'s `errno`.
 */
int access(const char *path, int /*mode*/) {
  struct stat status {};
  return stat(path, &status);
}

/**
 * @brief Refuses to change a file's permissions, which the card has none of.
 * @return `-1`, with `errno` `ENOSYS`.
 */
int chmod(const char * /*path*/, mode_t /*mode*/) {
  errno = ENOSYS;
  return kFailed;
}

/**
 * @brief Refuses to change a file's owner, which the card has none of.
 * @return `-1`, with `errno` `ENOSYS`.
 */
int chown(const char * /*path*/, uid_t /*owner*/, gid_t /*group*/) {
  errno = ENOSYS;
  return kFailed;
}

/**
 * @brief The user who runs this, the only one there is.
 * @return `0` (`kOnlyUser`).
 */
uid_t getuid() {
  return kOnlyUser;
}

/**
 * @brief Refuses to run a program, which Circle can't.
 * @return `-1`, with `errno` `ENOSYS`.
 */
int execvp(const char * /*file*/, char *const * /*argv*/) {
  errno = ENOSYS;
  return kFailed;
}

/**
 * @brief Refuses to set a file's times: Circle's file calls can't.
 * @return `-1`, with `errno` `ENOSYS`.
 */
int lutimes(const char * /*path*/, const struct timeval * /*times*/) {
  errno = ENOSYS;
  return kFailed;
}

/**
 * @brief An IPv4 address in dotted decimal.
 * @param address The address, any, in network byte order.
 * @return The text, `"0.0.0.0"` to `"255.255.255.255"`, in a buffer of
 *         `kAddressTextBytes` the next call writes over; not safe from two
 *         cores at once.
 */
char *inet_ntoa(struct in_addr address) {
  static std::array<char, kAddressTextBytes> s_Text{};
  const auto bytes = std::bit_cast<std::array<std::uint8_t, sizeof address.s_addr>>(address.s_addr);
  prvsly::TextLine line;
  line << std::get<0>(bytes) << '.' << std::get<1>(bytes) << '.' << std::get<2>(bytes) << '.' << std::get<3>(bytes);
  prvsly::CopyText(line.View(), s_Text);
  return s_Text.data();
}

/**
 * @brief `stat()`, with a volume's root answered as a folder.
 * @param path The path; a root as `prvsly::IsVolumeRoot()` reads it, such
 *        as `"/"` or `"SD:/"`, is answered here, any other goes on to the C
 *        library.
 * @param status Where the file's status goes. For a root: all `0` but its
 *        mode, `kRootMode`, and one link.
 * @return `0`, or `-1` with `errno` set.
 */
int __wrap_stat(const char *path, struct stat *status) {  // NOLINT(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp): the linker's --wrap names it
  if (path != nullptr && status != nullptr && prvsly::IsVolumeRoot(path)) {
    *status = {};
    status->st_mode = kRootMode;
    status->st_nlink = 1;
    return 0;
  }
  return __real_stat(path, status);
}

}  // extern "C"
