/**
 * @file kernel_routes.hpp
 * @brief The route that installs a new kernel on the Pi, in pieces.
 *
 * | Route                            | What it does                                        |
 * |----------------------------------|-----------------------------------------------------|
 * | `POST /api/kernel?offset&total`  | A piece of a kernel, as the body (`KernelUpload`).  |
 *
 * The route needs a session; the frame sees to that before the set is asked.
 * The kernel goes only where the firmware of the running board loads it from,
 * which the store knows (`CardKernelStore` in
 * `boards/raspberry-pi/admin/card_kernel_store.hpp`). The last piece puts it
 * in place (`PutKernelInPlace()`), and it starts at the next restart.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_KERNEL_KERNEL_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_KERNEL_KERNEL_ROUTES_HPP_

#include "interface/admin-frame/routes.hpp"
#include "interface/admin-kernel/kernel_store.hpp"
#include "interface/admin-kernel/kernel_upload.hpp"

#include <string_view>

namespace prvsly::admin {

/// The path of the route: `"/api/kernel"`.
inline constexpr std::string_view kKernelRoute = "/api/kernel";

/// The reason of a piece that does not continue the kernel: `"kernel.upload-out-of-order"`, answered `409`; the kernel is sent again from `offset=0`.
inline constexpr std::string_view kReasonKernelOutOfOrder = "kernel.upload-out-of-order";

/// The reason of a piece or a kernel the card could not keep: `"kernel.upload-not-kept"`, answered `503`; the kernel in place stays.
inline constexpr std::string_view kReasonKernelNotKept = "kernel.upload-not-kept";

/** @brief The route that installs a kernel. */
class KernelRoutes final : public Routes {
public:
  /**
   * @brief The route over a place to keep a kernel.
   * @param store Where an uploaded kernel is kept; it outlives the set.
   */
  explicit KernelRoutes(KernelStore &store) : m_Upload(store) {}

  /**
   * @brief Which routes the set has.
   * @param method The method.
   * @param path The path.
   * @return `kSession` for `POST` of `kKernelRoute`; `kNone` for any other path and method.
   */
  [[nodiscard]] RouteAccess AccessOf(http::Method method, std::string_view path) const override;

  /**
   * @brief Takes a piece of the kernel.
   * @param request The request: `offset` from `0` to `total`, `total` from `1` to `kKernelBytesMax`, and the piece as its body.
   * @param answer Where the answer goes: `{"ok":true}` for a piece kept and for the last, which puts the kernel in place; `400` with `request.unreadable` for a query or a piece out of range; `409` with `kReasonKernelOutOfOrder`; `503` with `kReasonKernelNotKept`.
   */
  void Handle(const Request &request, Answer &answer) override;

private:
  KernelUpload m_Upload;  ///< The kernel on its way; nothing begun at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_KERNEL_KERNEL_ROUTES_HPP_
