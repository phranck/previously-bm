/**
 * @file networking.h
 * @brief The machine's network as the emulator uses it: its state, Wi-Fi
 *        networks around, and TCP and UDP for the NeXT's own network.
 *
 * The NeXT's network (`emulator/previous/sockets/`) goes through the
 * machine's own sockets, not the C library's. On the Pi the C library's
 * socket calls hold the lock on the table of open files while they wait,
 * `connect()` for seconds or minutes, so that a file opened meanwhile, a
 * ROM or a disk, would wait for ever, and the Pi with it. On the Pi
 * core 0 owns Circle's network and runs these calls there
 * (`boards/raspberry-pi/network/`). Only
 * `prvsly_tcp_connect()` and `prvsly_wifi_scan()` wait: the first in the
 * background (`prvsly_run_in_background()` in `host/system.h`), the second
 * in the Control Board's Network panel. The desktop simulator uses the host's own
 * sockets
 * (`boards/desktop/network/host_network.hpp`).
 *
 * This header is C, for the emulator's C as much as the kernel's C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_HOST_NETWORKING_H_
#define PRVSLY_HOST_NETWORKING_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief What the TCP and UDP calls answer instead of a connection, a socket or a count. */
enum {
	/** `-1`: no connection could be made, or the connection or socket is
	    closed or broken, or names none. The socket table fails the NeXT's
	    connect with `ECONNREFUSED`, closes a connection that receives it,
	    and fails a send with `EPIPE` on TCP and `ENETUNREACH` on UDP. */
	PRVSLY_SOCKET_FAILED = -1,
	/** `-2`, from `prvsly_tcp_connect()` alone: there is no such host or
	    port. The socket table fails the NeXT's connect with
	    `EHOSTUNREACH`. */
	PRVSLY_SOCKET_NO_SUCH_HOST = -2
};

/**
 * @brief The machine's IP address as text, when the network is up.
 *
 * The front end shows the admin's notification with the web UI's address as
 * soon as there is one and the admin listens, while the `admin` setting is on
 * (`AdminAddress()`, `ShowNetworkAddress()` and `ShowAdmin()` in
 * `emulator/previous/machine/front_end.cpp`).
 *
 * @param address Where it goes, as dotted text with its NUL, such as
 *        `"192.168.1.50"`.
 * @param size The bytes @p address holds. On the Pi `16` hold any address
 *        (`kAddressBytes` in `boards/raspberry-pi/network/link.hpp`), and a
 *        buffer too small gets nothing; the desktop simulator cuts the
 *        address to fit. The front end passes `48`.
 * @return `1` with the address. `0` before the network has one, without a
 *         network, and on the Pi with a buffer too small, and @p address is
 *         then left as it was. The desktop simulator has the address of
 *         `PRVSLY_SIM_IP` from its 100th frame on (`kAddressFrame` in
 *         `boards/desktop/simulator/simulator.cpp`), and none without it.
 */
int prvsly_network_address(char *address, unsigned size);

/**
 * @brief The code the admin is claimed with while it has no password.
 *
 * The front end shows the code over the NeXT's picture while there is one, on
 * a line of its own in the admin's notification (`ShowAdmin()` in
 * `emulator/previous/machine/front_end.cpp`), since only somebody who sees the
 * screen may set the admin's password (`interface/admin-access/claim_code.hpp`).
 *
 * @param code Where it goes, its digits and a NUL, cut to fit; `9` bytes hold
 *        all `8` digits. The front end passes `16`.
 * @param size The bytes @p code holds, any; nothing is written for `0`.
 * @return `1` with a code. `0` without one, and @p code is then left as it
 *         was: on the Pi before the admin has started, without an admin, and
 *         once the admin has a password (`PublishedClaimCode()` in
 *         `boards/raspberry-pi/admin/shown_claim_code.hpp`). The desktop
 *         simulator runs no admin and always answers `0`.
 */
int prvsly_admin_claim_code(char *code, unsigned size);

/**
 * @brief The port the admin listens on.
 *
 * The front end shows the web UI's address with it, the port left out where
 * it is HTTP's own (`WebAddress()` in `core/network/web_address.hpp`), and
 * only once the admin listens (`ShowNetworkAddress` in
 * `emulator/previous/machine/front_end.cpp`).
 *
 * @return On the Pi `8810`, or `8080` where the admin could not listen on
 *         `8810` (`kAdminPort` and `kAdminFallbackPort` in
 *         `core/network/web_address.hpp`); `0` before the admin listens and
 *         without an admin (`PublishedAdminPort()` in
 *         `boards/raspberry-pi/admin/shown_port.hpp`). The desktop simulator
 *         runs no admin and always answers `8810`, so its notification shows
 *         as a Pi's does.
 */
unsigned prvsly_admin_port(void);

/**
 * @brief The name the machine has on the network, without `.local`.
 *
 * The NeXT's `gethostname()` copies it (`prvsly_socket_gethostname` in
 * `emulator/previous/sockets/socket_calls.cpp`).
 *
 * @return The name. On the Pi it is the one the mDNS responder settled on,
 *         which is the `hostname` setting, or it with `-2` and on while
 *         another host has the name (`NetworkName` in
 *         `boards/raspberry-pi/network/name.cpp`). Before the responder
 *         settles it is the hostname the network started with, and
 *         `"previously"` without a usable `hostname` or without a network.
 *         Its text stays readable as long as the Pi runs, and changes when
 *         the responder moves to another name. In the desktop simulator it
 *         is the `hostname` setting if that is a hostname, else
 *         `"previously"` (`prvsly_hostname()`), valid until the setting
 *         changes.
 */
const char *prvsly_network_name(void);

/**
 * @brief The network's state, for people.
 *
 * The Control Board's Info panel shows it (`interface/f12/front/menu_front.cpp`).
 *
 * @param text Where it goes, with its NUL, cut to fit. On the Pi it is
 *        `"Ethernet "` or `"Wi-Fi "` and the address once the network has
 *        one, and before that the state (`NetworkStateText` in
 *        `boards/raspberry-pi/network/link.cpp`): `"Off"`,
 *        `"Ethernet starting"`, `"Ethernet: waiting for address"`,
 *        `"Ethernet failed"`, `"Wi-Fi: no network chosen"`,
 *        `"Wi-Fi starting"`, `"Wi-Fi failed"`, `"Wi-Fi connecting"` or
 *        `"Wi-Fi: firmware missing"`. In the desktop simulator it is
 *        `"Wi-Fi "` and the address, or `"Off"`.
 * @param size The bytes @p text holds, any; nothing is written for `0`. The
 *        Control Board passes `64` (`kStatusBytes`).
 */
void prvsly_network_status(char *text, unsigned size);

/** The bytes a Wi-Fi network's name takes with its NUL: `33`, the `32` of
 *  `prvsly::kSsidBytesMax` in `core/network/wifi_scan.hpp` and one more. It
 *  sizes `prvsly_wifi_network::ssid`. */
#define PRVSLY_WIFI_SSID_BYTES 33

/**
 * @brief A Wi-Fi network found by `prvsly_wifi_scan()`.
 *
 * The Control Board's Network panel lists them, the strongest first, and the one
 * chosen becomes the network the Pi joins after a reboot
 * (`interface/f12/menu_settings.hpp`).
 */
struct prvsly_wifi_network {
	/** Its name, `1` to `32` bytes and a NUL. The Pi's scan cuts a longer
	    one to `32` bytes (`prvsly::AccessPoint`). The menu lists the
	    network by it. */
	char ssid[PRVSLY_WIFI_SSID_BYTES];
	/** Its name's bytes before the terminating NUL, including any embedded
	    NUL. This keeps the name's full byte identity for the menu. */
	unsigned ssid_length;
	/** Its strongest signal heard, in dBm, from `-32768` to `32767` as the
	    Pi's Wi-Fi chip reports it. The menu orders the list by it and calls
	    it strong, good or weak (`NetworkNote()`). */
	int signal;
	/** `1` if it needs a password, `0` if it is open. The menu calls it
	    secure or open, and keeps a password typed earlier only for the same
	    secure network. */
	int secure;
};

/**
 * @brief Scans for Wi-Fi networks for a few seconds, letting the machine's
 *        tasks run meanwhile.
 *
 * On the Pi the scan listens for 4 s and looks at what the chip heard every
 * 100 ms (`ScanWifi` in `boards/raspberry-pi/network/link.cpp`), waiting in
 * between through `SleepAsATask()` on core 0, so Circle's other tasks run
 * while core 1 waits for the result. The desktop simulator answers at once, with
 * four networks that seem to be around.
 *
 * @param networks Where they go, room for @p max of them.
 * @param max The most @p networks holds, any; `0` or less takes none. The
 *        Pi takes at most `32` (`kScanNetworksMax` in
 *        `boards/raspberry-pi/kernel/host_entry.cpp`), the desktop simulator
 *        `4`. The Control Board passes `20` (`kNetworksMax` in
 *        `interface/f12/network/network_panel.hpp`).
 * @return How many it found, from `0` to the smaller of @p max and the
 *         board's most; `0` also when the Pi's chip doesn't start a scan.
 *         `-1` if Wi-Fi isn't running: on the Pi it starts only with the
 *         `network` setting `wifi`, and in the desktop simulator only with
 *         `PRVSLY_SIM_WIFI` set.
 */
int prvsly_wifi_scan(struct prvsly_wifi_network *networks, int max);

/**
 * @brief Connects over TCP, waiting for it; run it in the background.
 *
 * The emulator's socket table calls it in the background for a NeXT's
 * connection to anywhere outside 127.0.0.0/8 (`RunConnect` in
 * `emulator/previous/sockets/socket_table.cpp`). A connection makes the
 * NeXT's socket connected; `-2` makes its connect fail with
 * `EHOSTUNREACH`, and `-1` with `ECONNREFUSED`.
 *
 * @param host The host's name or IPv4 address; the socket table passes the
 *        NeXT's destination as dotted text. On the Pi, Circle's DNS client
 *        resolves it (`CDNSClient`); in the desktop simulator the host's
 *        `getaddrinfo()` does.
 * @param port The port, as decimal text: `1` to `65535` on the Pi.
 * @return A connection, `0` or more: on the Pi from `0` to `15`, as it
 *         holds 16 at once (`kTcpConnections` in
 *         `boards/raspberry-pi/network/sockets.cpp`), in the desktop
 *         simulator the host's socket. `-1` if it can't connect: on the Pi
 *         the network isn't up or all 16 are taken, and on both the
 *         connection fails. `-2` if there is no such host or port: on the Pi
 *         @p host or @p port is `NULL`, the port isn't a number from `1` to
 *         `65535`, or the name doesn't resolve; in the desktop simulator
 *         `getaddrinfo()` finds no IPv4 address for them.
 */
int prvsly_tcp_connect(const char *host, const char *port);

/**
 * @brief Takes what a TCP connection received, without waiting.
 *
 * On the Pi a segment received is kept until all of it is read, so a small
 * @p size loses nothing.
 *
 * @param connection A connection `prvsly_tcp_connect()` gave; any other
 *        number counts as broken.
 * @param buffer Where it goes, room for @p size bytes.
 * @param size The bytes @p buffer holds, any. The socket table reads
 *        `2048` at a time (`kReadAheadBytes` in
 *        `emulator/previous/sockets/socket_table.cpp`).
 * @return The bytes received, from `0` to @p size, `0` if none came just
 *         now or @p size is `0`; or `-1` if the connection is closed or broken, which the
 *         desktop simulator says also for the other end's close. After `-1`
 *         the socket table closes the connection, and the NeXT reads its
 *         end.
 */
int prvsly_tcp_recv(int connection, void *buffer, unsigned size);

/**
 * @brief Sends over a TCP connection, without waiting.
 * @param connection A connection `prvsly_tcp_connect()` gave; any other
 *        number counts as broken.
 * @param buffer What to send.
 * @param size Its bytes, any; `0` sends nothing.
 * @return The bytes taken, from `0` to @p size. `0` for a @p size of `0`,
 *         and when none could go just now, which fails the NeXT's send with
 *         `EAGAIN`. `-1` if the connection is closed or broken, which fails
 *         the NeXT's send with `EPIPE`.
 */
int prvsly_tcp_send(int connection, const void *buffer, unsigned size);

/**
 * @brief Ends a TCP connection's sending, and keeps it for receiving.
 *
 * The other end gets a FIN after what was sent before, and reads to its
 * end; it may go on sending until it closes too, and `prvsly_tcp_recv()`
 * takes that. The socket table calls it when the NeXT ends a connection's
 * sending with `shutdown()`, as SLiRP does once a program on the NeXT has
 * closed its socket (`sofcantsendmore()` in Previous's
 * `src/slirp/socket.c`). A connection that is closed or broken meanwhile
 * shows that at the next `prvsly_tcp_recv()`.
 *
 * @param connection A connection `prvsly_tcp_connect()` gave. Any other
 *        number is left alone, and a second call does nothing.
 */
void prvsly_tcp_shutdown(int connection);

/**
 * @brief Closes a TCP connection.
 *
 * The socket table closes one when the NeXT closes its socket, when it
 * broke, and when it was made for a socket the NeXT closed meanwhile.
 *
 * @param connection A connection `prvsly_tcp_connect()` gave. On the Pi any
 *        other number is left alone; the desktop simulator closes any host
 *        socket from `0` up.
 */
void prvsly_tcp_close(int connection);

/**
 * @brief Makes a UDP socket, for the NeXT's DNS and whatever else it sends.
 *
 * The socket table makes one for a NeXT's socket the first time it sends a
 * datagram to anywhere outside 127.0.0.0/8, and `-1` makes that send fail
 * with `ENETUNREACH`.
 *
 * @return A handle, `0` or more: on the Pi from `0` to `15`, as it holds 16
 *         at once (`kUdpSockets` in
 *         `boards/raspberry-pi/network/sockets.cpp`), in the desktop
 *         simulator the host's socket. `-1` if it can't: on the Pi the
 *         network isn't up, all 16 are taken, or the socket can't be bound.
 */
int prvsly_udp_open(void);

/**
 * @brief Sends a datagram, without waiting.
 * @param handle A socket `prvsly_udp_open()` gave; any other one is an
 *        error.
 * @param ip Where to, any IPv4 address, in network byte order.
 * @param port Its port, in host byte order, from `0` to `65535`; on the Pi a
 *        larger one is an error. The socket table turns the NeXT's port
 *        into host byte order for it.
 * @param data The datagram.
 * @param size Its bytes, any; `0` sends nothing.
 * @return The bytes sent; `0` for none, as for an empty datagram or, in the
 *         desktop simulator, one that can't go just now; `-1` on an error.
 *         The socket table makes the NeXT's send fail with `ENETUNREACH`
 *         for `-1`, and counts a `0` as sent and dropped, as a full network
 *         drops a datagram.
 */
int prvsly_udp_send(int handle, uint32_t ip, unsigned port, const void *data, unsigned size);

/**
 * @brief Takes a datagram that has arrived, without waiting.
 * @param handle A socket `prvsly_udp_open()` gave; any other one is an
 *        error.
 * @param buffer Where it goes, room for @p size bytes.
 * @param size The bytes @p buffer holds, any. The socket table takes
 *        `2048` at a time (`kOutsideDatagramBytes` in
 *        `emulator/previous/sockets/socket_table.cpp`).
 * @param ip Where its sender's address goes, in network byte order; written
 *        only with a datagram.
 * @param port Where its sender's port goes, in host byte order; written
 *        only with a datagram.
 * @return Its length, `0` if none has arrived, or `-1` on an error.
 */
int prvsly_udp_recv(int handle, void *buffer, unsigned size, uint32_t *ip, unsigned *port);

/**
 * @brief Closes a UDP socket.
 *
 * The socket table closes one when the NeXT closes its socket.
 *
 * @param handle A socket `prvsly_udp_open()` gave. On the Pi any other
 *        handle is left alone; the desktop simulator closes any host socket
 *        from `0` up.
 */
void prvsly_udp_close(int handle);

/**
 * @brief The DNS server the network uses.
 *
 * SLiRP, the NeXT's network, takes it as the NeXT's DNS server where it
 * has none of its own or only the loopback, and logs it
 * (`emulator/previous/network/slirp_calls.cpp`).
 *
 * @param ip Where it goes, in network byte order; written only with a
 *        server. On the Pi it is the one DHCP gave, in the desktop simulator
 *        the first `nameserver` in the host's `/etc/resolv.conf`.
 * @return `1` with a server; `0` without one, as without a network.
 */
int prvsly_dns_server(uint32_t *ip);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_HOST_NETWORKING_H_ */
