"""A WebSocket client for the admin's Terminal, `GET /api/terminal` (interface/admin-terminal/terminal_routes.hpp), as
tests/pi/checks.py's terminal check opens it.

open_session() sends the handshake a browser sends from the admin's own page: the session's cookie, an Origin, and
the Terminal's protocol (PROTOCOL). Every frame it sends is masked, as RFC 6455 asks of a client, and every frame the
admin sends back is read unmasked, as it asks of a server. A handshake the admin refuses raises testloop.Refused with
the reason the admin names, as every other refused request of the test loop does.

    session = terminal_client.open_session(address, port, cookie, origin)
    session.greet("me", 24, 80)
    output = session.wait_for(b"prvsly", 30)
    session.keys(b"logout\\r")
    code = session.wait_for_close(30)
"""

import base64
import hashlib
import json
import os
import socket
import struct
import time

import testloop

# The route the Terminal opens its WebSocket on (kPathTerminal in interface/admin-frame/capabilities.hpp).
TERMINAL_PATH = "/api/terminal"
# The protocol the Terminal speaks, which a handshake has to offer (kTerminalProtocol in
# interface/admin-terminal/terminal_channel.hpp): `previously`.
PROTOCOL = "previously"
# The GUID RFC 6455 appends to a handshake's key before the accept value is hashed from it.
ACCEPT_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
# The bytes of a handshake's key before it is written in base64: `16`, as RFC 6455 asks.
KEY_BYTES = 16
# The WebSocket version a handshake asks for: `13`, the one of RFC 6455.
WEBSOCKET_VERSION = "13"
# The status of a handshake the admin accepts: `101` Switching Protocols.
STATUS_SWITCHING = 101
# What ends the head of an HTTP answer.
HEAD_END = b"\r\n\r\n"
# What ends a line of it.
LINE_END = b"\r\n"
# The most bytes the head of the admin's answer to a handshake may take: `8192`, far more than it writes.
HEAD_BYTES_MAX = 8192
# The bytes one read of the socket takes at most: `4096`, the payload of the admin's largest frame
# (kWebSocketBinaryBytesMax in interface/admin-http/websocket_frame.hpp).
READ_BYTES = 4096

# The opcodes of the frames (RFC 6455, section 5.2, WebSocketOpcode in interface/admin-http/websocket_frame.hpp).
OPCODE_TEXT = 0x1
OPCODE_BINARY = 0x2
OPCODE_CLOSE = 0x8
OPCODE_PING = 0x9
OPCODE_PONG = 0xA
# The bit of a frame's first byte that says it is the last of its message.
FIN_BIT = 0x80
# The part of a frame's first byte that holds its opcode.
OPCODE_BITS = 0x0F
# The bit of a frame's second byte that says its payload is masked.
MASK_BIT = 0x80
# The part of a frame's second byte that holds its payload's length, or LENGTH_16 or LENGTH_64.
LENGTH_BITS = 0x7F
# The second byte's length that says a 16-bit length follows: `126`; a payload of less is given in that byte.
LENGTH_16 = 126
# The one that says a 64-bit length follows: `127`.
LENGTH_64 = 127
# The largest payload whose length a 16-bit length holds: `65535`.
LENGTH_16_MAX = 0xFFFF
# The bytes of a frame's mask: `4`.
MASK_BYTES = 4
# The bytes of a close frame's code: `2`, which a close frame without a code leaves out.
CLOSE_CODE_BYTES = 2
# The code a close frame says the session ended normally with: `1000`, which the check sends to end one.
CLOSE_NORMAL = 1000
# What close_code() gives for a close frame without a code: `1005`, as RFC 6455 names that case.
CLOSE_NO_CODE = 1005

# The members of the frames the Terminal takes as text (TerminalChannel::Greet() and Resize() in
# interface/admin-terminal/terminal_channel.cpp): the greeting's name to type and size, and a resize's new size.
LOGIN_MEMBER = "login"
SIZE_MEMBER = "size"
RESIZE_MEMBER = "resize"


class TerminalFault(testloop.TestLoopError):
    """The admin's Terminal did not do what the protocol says, or the NeXT's output did not come in time."""


def handshake_key():
    """A new key for a handshake: KEY_BYTES random bytes in base64, as RFC 6455 asks."""
    return base64.b64encode(os.urandom(KEY_BYTES)).decode("ascii")


def accept_for(key):
    """The value the admin has to answer KEY, a handshake's key, with in Sec-WebSocket-Accept: the SHA-1 of KEY and
    ACCEPT_GUID in base64 (RFC 6455, section 4.2.2)."""
    return base64.b64encode(hashlib.sha1((key + ACCEPT_GUID).encode("ascii")).digest()).decode("ascii")


def client_frame(opcode, payload, mask):
    """PAYLOAD, bytes, as one frame of OPCODE a client sends: the last of its message, masked with MASK, MASK_BYTES
    bytes, and its length in the second byte, or in 16 or 64 bits after it where it is LENGTH_16 or more."""
    length = len(payload)
    if length < LENGTH_16:
        head = struct.pack("!BB", FIN_BIT | opcode, MASK_BIT | length)
    elif length <= LENGTH_16_MAX:
        head = struct.pack("!BBH", FIN_BIT | opcode, MASK_BIT | LENGTH_16, length)
    else:
        head = struct.pack("!BBQ", FIN_BIT | opcode, MASK_BIT | LENGTH_64, length)
    masked = bytes(byte ^ mask[index % MASK_BYTES] for index, byte in enumerate(payload))
    return head + mask + masked


def read_frame(read_exactly):
    """One frame the admin sends, read with READ_EXACTLY, a function that returns exactly as many bytes as it is
    asked for, as (opcode, payload). Raises TerminalFault for a frame that is masked or not the last of its message,
    as the admin sends each message in one frame and never masks one."""
    first, second = struct.unpack("!BB", read_exactly(2))
    if not first & FIN_BIT:
        raise TerminalFault("the admin sent a message in more than one frame")
    if second & MASK_BIT:
        raise TerminalFault("the admin sent a masked frame")
    length = second & LENGTH_BITS
    if length == LENGTH_16:
        length = struct.unpack("!H", read_exactly(2))[0]
    elif length == LENGTH_64:
        length = struct.unpack("!Q", read_exactly(8))[0]
    return first & OPCODE_BITS, read_exactly(length)


def close_code(payload):
    """The code the payload of a close frame, PAYLOAD, holds, or CLOSE_NO_CODE where it holds none."""
    if len(payload) < CLOSE_CODE_BYTES:
        return CLOSE_NO_CODE
    return struct.unpack("!H", payload[:CLOSE_CODE_BYTES])[0]


def handshake(host_header, cookie, origin, key):
    """The bytes of the handshake for the Terminal's route: a GET of TERMINAL_PATH with HOST_HEADER, the
    "address:port" the admin is reached at, KEY, the protocol PROTOCOL, and the Cookie header COOKIE and Origin ORIGIN
    where they are not None."""
    lines = ["GET %s HTTP/1.1" % TERMINAL_PATH, "Host: %s" % host_header, "Upgrade: websocket",
             "Connection: Upgrade", "Sec-WebSocket-Key: %s" % key, "Sec-WebSocket-Version: %s" % WEBSOCKET_VERSION,
             "Sec-WebSocket-Protocol: %s" % PROTOCOL]
    if origin is not None:
        lines.append("Origin: %s" % origin)
    if cookie is not None:
        lines.append("Cookie: %s" % cookie)
    return ("\r\n".join(lines) + "\r\n\r\n").encode("ascii")


def parse_head(head):
    """HEAD, the bytes of an HTTP answer's head without HEAD_END, as its status and its header fields, by their names
    in lower case. Raises TerminalFault where the first line names no status."""
    lines = head.split(LINE_END)
    parts = lines[0].decode("latin-1").split(" ", 2)
    if len(parts) < 2 or not parts[1].isdigit():
        raise TerminalFault("the admin answered the handshake with %r" % lines[0])
    fields = {}
    for line in lines[1:]:
        name, _, value = line.decode("latin-1").partition(":")
        fields[name.strip().lower()] = value.strip()
    return int(parts[1]), fields


class TerminalSession:
    """A WebSocket to the admin's Terminal on CONNECTION. PENDING holds the bytes read from it and not taken yet,
    OUTPUT all the NeXT sent, CLOSED_WITH the code of the admin's close frame, None before one, and DEADLINE the time
    of time.monotonic() past which a read gives up (receive())."""

    def __init__(self, connection, pending):
        """Takes CONNECTION, the socket, and PENDING, the bytes read from it before, if any."""
        self.connection = connection
        self.pending = bytearray(pending)
        self.output = bytearray()
        self.closed_with = None
        self.deadline = None

    def send(self, opcode, payload):
        """Sends PAYLOAD, bytes, as one masked frame of OPCODE (client_frame())."""
        self.connection.sendall(client_frame(opcode, payload, os.urandom(MASK_BYTES)))

    def greet(self, login, rows, columns):
        """Sends the greeting: the name LOGIN the admin types at the NeXT's login prompt, and the terminal's size,
        ROWS by COLUMNS."""
        self.send(OPCODE_TEXT, json.dumps({LOGIN_MEMBER: login, SIZE_MEMBER: [rows, columns]}).encode("utf-8"))

    def resize(self, rows, columns):
        """Sends a resize to ROWS by COLUMNS."""
        self.send(OPCODE_TEXT, json.dumps({RESIZE_MEMBER: [rows, columns]}).encode("utf-8"))

    def keys(self, typed):
        """Sends TYPED, bytes, as keystrokes."""
        self.send(OPCODE_BINARY, typed)

    def receive(self):
        """Adds what the socket holds next to PENDING, READ_BYTES at most. Raises testloop.NoAnswer where the admin
        ends the connection or is silent past the session's deadline."""
        left = self.deadline - time.monotonic()
        if left <= 0:
            raise testloop.NoAnswer("the Terminal sent nothing more in time")
        self.connection.settimeout(left)
        try:
            piece = self.connection.recv(READ_BYTES)
        except socket.timeout as error:
            raise testloop.NoAnswer("the Terminal sent nothing more in time") from error
        if not piece:
            raise testloop.NoAnswer("the admin ended the Terminal's connection without a close frame")
        self.pending += piece

    def read_exactly(self, count):
        """COUNT bytes from the socket, after those PENDING holds (receive())."""
        while len(self.pending) < count:
            self.receive()
        taken = bytes(self.pending[:count])
        del self.pending[:count]
        return taken

    def next_frame(self):
        """Reads the next frame the admin sends and acts on it: a binary frame's bytes join OUTPUT, a ping is
        answered with a pong, and a close frame's code goes into CLOSED_WITH and is sent back, as RFC 6455 asks.
        Raises TerminalFault for a text frame, which the admin never sends, or any other opcode."""
        opcode, payload = read_frame(self.read_exactly)
        if opcode == OPCODE_BINARY:
            self.output += payload
        elif opcode == OPCODE_PING:
            self.send(OPCODE_PONG, payload)
        elif opcode == OPCODE_CLOSE:
            self.closed_with = close_code(payload)
            self.send(OPCODE_CLOSE, payload[:CLOSE_CODE_BYTES])
        elif opcode != OPCODE_PONG:
            raise TerminalFault("the admin sent a frame with opcode %d" % opcode)

    def wait_for(self, text, seconds):
        """Reads the admin's frames until OUTPUT, all the NeXT sent so far, holds TEXT, bytes, and returns OUTPUT.
        Raises TerminalFault where the session closes first or SECONDS pass, naming the end of OUTPUT."""
        self.deadline = time.monotonic() + seconds
        while text not in self.output:
            if self.closed_with is not None:
                raise TerminalFault("the Terminal closed with %d before %r came; it ended with %r"
                                    % (self.closed_with, text, bytes(self.output[-READ_BYTES:])))
            try:
                self.next_frame()
            except testloop.NoAnswer as failure:
                raise TerminalFault("%r did not come within %d s (%s); the output ended with %r"
                                    % (text, seconds, failure, bytes(self.output[-READ_BYTES:]))) from failure
        return bytes(self.output)

    def wait_for_close(self, seconds):
        """Reads the admin's frames until it closes the session, within SECONDS, and returns its close code. Raises
        testloop.NoAnswer where it does not."""
        self.deadline = time.monotonic() + seconds
        while self.closed_with is None:
            self.next_frame()
        return self.closed_with

    def close(self):
        """Ends the session from this side, as a browser's tab does: a close frame with CLOSE_NORMAL where the admin
        has not closed it, and the socket."""
        try:
            if self.closed_with is None:
                self.send(OPCODE_CLOSE, struct.pack("!H", CLOSE_NORMAL))
        except OSError:
            pass
        self.connection.close()


def open_session(address, port, cookie, origin, seconds):
    """Opens the Terminal's WebSocket on the admin at ADDRESS and PORT with COOKIE, a Cookie header, and ORIGIN, each
    left out where None, and returns the TerminalSession, within SECONDS.

    Raises testloop.Refused where the admin answers the handshake with another status than STATUS_SWITCHING, with the
    reason its body names, TerminalFault where it accepts it with another accept value or protocol than RFC 6455 and
    PROTOCOL ask, and testloop.NoAnswer where it cannot be reached or does not answer in time."""
    host_header = ("[%s]:%d" if ":" in address else "%s:%d") % (address, port)
    key = handshake_key()
    try:
        connection = socket.create_connection((address, port), timeout=seconds)
    except OSError as error:
        raise testloop.NoAnswer("GET %s: %s" % (TERMINAL_PATH, error)) from error
    session = TerminalSession(connection, b"")
    session.deadline = time.monotonic() + seconds
    try:
        connection.sendall(handshake(host_header, cookie, origin, key))
        while HEAD_END not in session.pending:
            if len(session.pending) > HEAD_BYTES_MAX:
                raise TerminalFault("the admin's answer to the handshake has no end of its head")
            session.receive()
        head, _, rest = bytes(session.pending).partition(HEAD_END)
        session.pending = bytearray(rest)
        status, fields = parse_head(head)
        if status != STATUS_SWITCHING:
            length = int(fields.get("content-length", "0"))
            body = session.read_exactly(length) if length else b""
            raise testloop.Refused("GET", TERMINAL_PATH, status, body.decode("utf-8", "replace").strip())
        if fields.get("sec-websocket-accept") != accept_for(key):
            raise TerminalFault("the admin accepted the handshake with %r rather than %r"
                                % (fields.get("sec-websocket-accept"), accept_for(key)))
        if fields.get("sec-websocket-protocol") != PROTOCOL:
            raise TerminalFault("the admin accepted the handshake with the protocol %r rather than %r"
                                % (fields.get("sec-websocket-protocol"), PROTOCOL))
    except (testloop.TestLoopError, OSError):
        connection.close()
        raise
    return session
