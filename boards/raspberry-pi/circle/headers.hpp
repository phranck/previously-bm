/**
 * @file headers.hpp
 * @brief Circle's headers that don't build with the bar's warnings
 *        (`scripts/gates/bar.mk`).
 *
 * Some of Circle's headers define inline functions that leave their
 * parameters unused (`include/circle/sound/soundcontroller.h`, which
 * `soundbasedevice.h` and `usbsoundbasedevice.h` include;
 * `include/circle/usb/usbhostcontroller.h`, which the USB devices' headers,
 * `usbaudiostreaming.h` among them, and `input/console.h` include;
 * `include/circle/netdevice.h` and `include/circle/net/tcprejector.h`, which
 * the network's and the Wi-Fi chip's headers include), or convert `-1` to
 * `unsigned` (`include/circle/koptions.h`,
 * `include/circle/net/netbufferqueue.h`, which `tcpconnection.h` includes).
 * Code that meets the bar builds with those warnings as errors, so
 * `-Wunused-parameter` and `-Wsign-conversion` are switched off for these
 * headers here, and only here; that code includes them from this file alone.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_HEADERS_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_HEADERS_HPP_

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#include <circle/input/console.h>
#include <circle/koptions.h>
#include <circle/net/dnsclient.h>
#include <circle/net/netsubsystem.h>
#include <circle/net/ntpclient.h>
#include <circle/net/socket.h>
#include <circle/net/tcpconnection.h>
#include <circle/sound/pwmsoundbasedevice.h>
#include <circle/sound/soundbasedevice.h>
#include <circle/sound/usbsoundbasedevice.h>
#include <circle/usb/usbaudiostreaming.h>
#include <circle/usb/usbhcidevice.h>
#include <circle/usb/usbkeyboard.h>
#include <wlan/bcm4343.h>
#include <wlan/hostap/wpa_supplicant/wpasupplicant.h>
#pragma GCC diagnostic pop

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_HEADERS_HPP_
