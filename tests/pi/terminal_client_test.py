#!/usr/bin/env python3
"""Tests of terminal_client: the frames it sends and reads, the handshake it sends and the answers it takes, and that
its route and protocol are the admin's."""

import json
import re
import socket
import struct
import threading
import unittest

import terminal_client
import testloop

# The key and accept value of RFC 6455's own example (section 1.3).
RFC_KEY = "dGhlIHNhbXBsZSBub25jZQ=="
RFC_ACCEPT = "s3pPLMBiTxaQ9kYGzzhZRbK+xOo="
# A mask for the frames the tests build.
MASK = b"\x01\x02\x03\x04"
# The seconds a test's read may wait: `5`, far more than a local socket takes.
SECONDS = 5
# The headers that name the admin's route and protocol, read from the source.
CAPABILITIES_HEADER = "interface/admin-frame/capabilities.hpp"
CHANNEL_HEADER = "interface/admin-terminal/terminal_channel.hpp"
# The code the admin closes with once the NeXT's end closed (kCloseGoingAway in interface/admin-http/websocket_frame.hpp).
CLOSE_GOING_AWAY = 1001


def server_frame(opcode, payload, fin=True, mask=None):
    """PAYLOAD as one frame of OPCODE the admin sends: unmasked, unless MASK is given, and the last of its message
    where FIN."""
    first = (terminal_client.FIN_BIT if fin else 0) | opcode
    length = len(payload)
    mask_bit = terminal_client.MASK_BIT if mask else 0
    if length < terminal_client.LENGTH_16:
        head = struct.pack("!BB", first, mask_bit | length)
    else:
        head = struct.pack("!BBH", first, mask_bit | terminal_client.LENGTH_16, length)
    if mask:
        return head + mask + bytes(byte ^ mask[index % terminal_client.MASK_BYTES] for index, byte in enumerate(payload))
    return head + payload


def reader(data):
    """A read_exactly function over DATA, bytes."""
    position = [0]

    def read_exactly(count):
        """The next COUNT bytes of DATA."""
        taken = data[position[0]:position[0] + count]
        position[0] += count
        return taken

    return read_exactly


def client_frames(data):
    """The frames the client sent in DATA, each as its opcode and its payload with the mask taken off (unmasked())."""
    frames = []
    while data:
        opcode, payload, size = unmasked_with_size(data)
        frames.append((opcode, payload))
        data = data[size:]
    return frames


def unmasked(frame):
    """The opcode and payload of FRAME, a frame the client sent, with its mask taken off."""
    return unmasked_with_size(frame)[:2]


def unmasked_with_size(frame):
    """The opcode and payload of the frame the client sent that FRAME starts with, with its mask taken off, and the
    bytes it takes."""
    first, second = frame[0], frame[1]
    length = second & terminal_client.LENGTH_BITS
    offset = 2
    if length == terminal_client.LENGTH_16:
        length = struct.unpack("!H", frame[2:4])[0]
        offset = 4
    elif length == terminal_client.LENGTH_64:
        length = struct.unpack("!Q", frame[2:10])[0]
        offset = 10
    mask = frame[offset:offset + terminal_client.MASK_BYTES]
    payload = frame[offset + terminal_client.MASK_BYTES:offset + terminal_client.MASK_BYTES + length]
    return (first & terminal_client.OPCODE_BITS, bytes(byte ^ mask[index % terminal_client.MASK_BYTES] for index, byte in enumerate(payload)),
            offset + terminal_client.MASK_BYTES + length)


def constant(path, name):
    """The string NAME's `inline constexpr std::string_view` holds in the header at PATH."""
    with open(path, encoding="utf-8") as header:
        return re.search(r'%s = "([^"]*)"' % name, header.read()).group(1)


class FramesTest(unittest.TestCase):
    """The frames client_frame() builds and read_frame() reads."""

    def test_the_accept_value_is_rfc_6455s(self):
        self.assertEqual(terminal_client.accept_for(RFC_KEY), RFC_ACCEPT)

    def test_a_client_frame_is_masked_and_holds_its_length(self):
        for length in (0, 5, 125, 126, 200, 70000):
            with self.subTest(length=length):
                payload = bytes(index % 251 for index in range(length))
                frame = terminal_client.client_frame(terminal_client.OPCODE_BINARY, payload, MASK)
                self.assertTrue(frame[0] & terminal_client.FIN_BIT)
                self.assertTrue(frame[1] & terminal_client.MASK_BIT)
                self.assertEqual(unmasked(frame), (terminal_client.OPCODE_BINARY, payload))
                if length >= terminal_client.MASK_BYTES:
                    self.assertNotEqual(frame[-length:], payload)

    def test_a_server_frame_is_read_with_its_length(self):
        for length in (0, 3, 125, 300):
            with self.subTest(length=length):
                payload = b"x" * length
                read = reader(server_frame(terminal_client.OPCODE_BINARY, payload))
                self.assertEqual(terminal_client.read_frame(read), (terminal_client.OPCODE_BINARY, payload))

    def test_a_masked_or_split_server_frame_is_a_fault(self):
        for frame in (server_frame(terminal_client.OPCODE_BINARY, b"abc", mask=MASK),
                      server_frame(terminal_client.OPCODE_BINARY, b"abc", fin=False)):
            with self.subTest(frame=frame):
                with self.assertRaises(terminal_client.TerminalFault):
                    terminal_client.read_frame(reader(frame))

    def test_a_close_frame_gives_its_code_or_none(self):
        self.assertEqual(terminal_client.close_code(struct.pack("!H", CLOSE_GOING_AWAY) + b"bye"), CLOSE_GOING_AWAY)
        self.assertEqual(terminal_client.close_code(b""), terminal_client.CLOSE_NO_CODE)


class SourceTest(unittest.TestCase):
    """The route and the protocol are the admin's."""

    def test_the_route_and_the_protocol_are_the_admins(self):
        self.assertEqual(terminal_client.TERMINAL_PATH, constant(CAPABILITIES_HEADER, "kPathTerminal"))
        self.assertEqual(terminal_client.PROTOCOL, constant(CHANNEL_HEADER, "kTerminalProtocol"))


class FakeAdmin:
    """A server on a local port that reads one handshake into HANDSHAKE and answers it with ANSWER, a function of the
    handshake's key that gives the bytes to send, and then FRAMES, after which it keeps what the client sends in
    RECEIVED until the client closes."""

    def __init__(self, answer, frames=b""):
        """Listens on a free local port, and serves one connection in a thread of its own."""
        self.listener = socket.socket()
        self.listener.bind(("127.0.0.1", 0))
        self.listener.listen(1)
        self.port = self.listener.getsockname()[1]
        self.answer = answer
        self.frames = frames
        self.handshake = b""
        self.received = b""
        self.thread = threading.Thread(target=self.serve, daemon=True)
        self.thread.start()

    def serve(self):
        """Reads the handshake, answers it, and keeps what follows."""
        connection, _ = self.listener.accept()
        with connection:
            while terminal_client.HEAD_END not in self.handshake:
                self.handshake += connection.recv(terminal_client.READ_BYTES)
            key = re.search(rb"Sec-WebSocket-Key: (\S+)", self.handshake).group(1).decode("ascii")
            connection.sendall(self.answer(key) + self.frames)
            while True:
                piece = connection.recv(terminal_client.READ_BYTES)
                if not piece:
                    break
                self.received += piece
        self.listener.close()

    def finished(self):
        """Waits for the connection to end."""
        self.thread.join(SECONDS)


def accepted(key, accept=None, protocol=terminal_client.PROTOCOL):
    """The admin's answer to a handshake with KEY: 101 with ACCEPT, the right one where None, and PROTOCOL."""
    return ("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
            "Sec-WebSocket-Accept: %s\r\nSec-WebSocket-Protocol: %s\r\n\r\n"
            % (accept or terminal_client.accept_for(key), protocol)).encode("ascii")


def refused(status, reason):
    """The admin's refusal with STATUS and REASON, as JSON."""
    body = json.dumps({"ok": False, "reason": reason}).encode("utf-8")
    return lambda key: (b"HTTP/1.1 %d Refused\r\nContent-Type: application/json\r\nContent-Length: %d\r\n\r\n"
                        % (status, len(body))) + body


class SessionTest(unittest.TestCase):
    """open_session() and the session it gives against a FakeAdmin."""

    def open(self, admin, origin="http://127.0.0.1"):
        """A session to ADMIN with a cookie and ORIGIN."""
        return terminal_client.open_session("127.0.0.1", admin.port, "prvsly_session=abc", origin, SECONDS)

    def test_the_handshake_names_the_route_protocol_origin_and_cookie(self):
        admin = FakeAdmin(accepted)
        session = self.open(admin)
        session.close()
        admin.finished()
        head = admin.handshake.decode("ascii")
        self.assertTrue(head.startswith("GET /api/terminal HTTP/1.1\r\n"))
        for line in ("Host: 127.0.0.1:%d" % admin.port, "Upgrade: websocket", "Sec-WebSocket-Version: 13",
                     "Sec-WebSocket-Protocol: previously", "Origin: http://127.0.0.1", "Cookie: prvsly_session=abc"):
            self.assertIn(line + "\r\n", head)

    def test_a_refused_handshake_raises_with_the_reason(self):
        admin = FakeAdmin(refused(503, "stream.too-many"))
        with self.assertRaises(testloop.Refused) as raised:
            self.open(admin)
        admin.finished()
        self.assertEqual(raised.exception.reason, "stream.too-many")

    def test_a_wrong_accept_or_protocol_is_a_fault(self):
        for answer in (lambda key: accepted(key, accept=RFC_ACCEPT), lambda key: accepted(key, protocol="other")):
            with self.subTest(answer=answer):
                admin = FakeAdmin(answer)
                with self.assertRaises(terminal_client.TerminalFault):
                    self.open(admin)
                admin.finished()

    def test_output_is_gathered_until_the_text_and_the_close_is_answered(self):
        frames = (server_frame(terminal_client.OPCODE_BINARY, b"login: ") +
                  server_frame(terminal_client.OPCODE_PING, b"p") +
                  server_frame(terminal_client.OPCODE_BINARY, b"me\r\nhello") +
                  server_frame(terminal_client.OPCODE_CLOSE, struct.pack("!H", CLOSE_GOING_AWAY)))
        admin = FakeAdmin(accepted, frames)
        session = self.open(admin)
        session.greet("me", 24, 80)
        self.assertIn(b"hello", session.wait_for(b"hello", SECONDS))
        self.assertEqual(session.wait_for_close(SECONDS), CLOSE_GOING_AWAY)
        session.close()
        admin.finished()
        sent = client_frames(admin.received)
        self.assertEqual(sent[0][0], terminal_client.OPCODE_TEXT)
        self.assertEqual(json.loads(sent[0][1]), {"login": "me", "size": [24, 80]})
        self.assertEqual(sent[1:], [(terminal_client.OPCODE_PONG, b"p"),
                                    (terminal_client.OPCODE_CLOSE, struct.pack("!H", CLOSE_GOING_AWAY))])

    def test_a_close_before_the_text_is_a_fault(self):
        frames = server_frame(terminal_client.OPCODE_CLOSE, struct.pack("!H", CLOSE_GOING_AWAY))
        admin = FakeAdmin(accepted, frames)
        session = self.open(admin)
        with self.assertRaises(terminal_client.TerminalFault):
            session.wait_for(b"never", SECONDS)
        session.close()
        admin.finished()


if __name__ == "__main__":
    unittest.main()
