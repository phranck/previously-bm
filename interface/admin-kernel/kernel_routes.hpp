/**
 * @file kernel_routes.hpp
 * @brief The route that installs a new kernel on the Pi, sent as the body of one request.
 *
 * | Route              | What it does                                                     |
 * |--------------------|------------------------------------------------------------------|
 * | `POST /api/kernel` | A kernel, as the body, taken as it arrives (`KernelUpload`).     |
 *
 * The route needs a session; the frame sees to that before the set is asked.
 * The kernel goes only where the firmware of the running board loads it from,
 * which the store knows (`CardKernelStore` in
 * `boards/raspberry-pi/admin/card_kernel_store.hpp`). Once the body is whole,
 * the kernel is put in place (`PutKernelInPlace()`), and it starts at the next
 * restart. The admin takes one kernel at a time, whether it is sent here or
 * downloaded from a release (`KernelBlocks`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_KERNEL_KERNEL_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_KERNEL_KERNEL_ROUTES_HPP_

#include "interface/admin-frame/routes.hpp"
#include "interface/admin-kernel/kernel_blocks.hpp"
#include "interface/admin-kernel/kernel_upload.hpp"

#include <string_view>

namespace prvsly::admin {

/// The path of the route: `"/api/kernel"`.
inline constexpr std::string_view kKernelRoute = "/api/kernel";

/** @brief The route that installs a kernel. */
class KernelRoutes final : public Routes {
public:
  /**
   * @brief The route over the kernel on its way to the card.
   * @param blocks The kernel on its way, which the download of a release shares, so the store takes one kernel at a time; it outlives the set.
   */
  explicit KernelRoutes(KernelBlocks &blocks) : m_Upload(blocks) {}

  /**
   * @brief Which routes the set has.
   * @param method The method.
   * @param path The path.
   * @return `kSession` for `POST` of `kKernelRoute`; `kNone` for any other path and method.
   */
  [[nodiscard]] RouteAccess AccessOf(http::Method method, std::string_view path) const override;

  /**
   * @brief Whether the route takes a body larger than `kBodyBytesMax` as it arrives.
   * @param method The method.
   * @param path The path.
   * @return `true` for `POST` of `kKernelRoute`, whose body is a kernel of up to `kKernelBytesMax`; `false` for any other.
   */
  [[nodiscard]] bool TakesBody(http::Method method, std::string_view path) const override { return AccessOf(method, path) != RouteAccess::kNone; }

  /**
   * @brief Takes a kernel.
   * @param request The request: its body is the kernel, from `1` to `kKernelBytesMax` bytes as its `Content-Length` says, which the connection gives the upload whether it has read it already or it follows the head (`BodyFollows()`).
   * @param answer Where the answer goes: left to the upload (`Answer::TakeBody()`), which answers as `KernelUpload::Finish()` says once the body is whole; `400` with `request.unreadable` for a kernel of no bytes; `413` with `request.too-large` for one above `kKernelBytesMax`; `503` with `server.busy` while another kernel is on its way, sent this way or downloaded from a release; `503` with `kReasonKernelNotKept` if the store cannot begin one.
   */
  void Handle(const Request &request, Answer &answer) override;

private:
  KernelUpload m_Upload;  ///< The kernel on its way; nothing begun at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_KERNEL_KERNEL_ROUTES_HPP_
