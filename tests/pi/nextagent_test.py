#!/usr/bin/env python3
"""Tests of nextagent.py's broker and protocol against an agent written here in Python.

    python3 tests/pi/nextagent_test.py

The agent here speaks the protocol of `nextagent/nextagent.c` on the Mac: it runs commands with `/bin/sh -c`, writes
and reads files under a folder of its own, and keeps every request line, so the tests see what the broker sent. Only
Python's standard library is needed (docs/adr/0008).
"""

import contextlib
import errno
import io
import os
import socket
import subprocess
import tempfile
import threading
import time
import unittest
from unittest import mock

import nextagent
import check_card  # noqa: E402  (scripts/build, on the path through testloop)

# The address the agent here connects from, which the requests name.
LOOPBACK = "127.0.0.1"
# The NeXT's host name the agent here gives in its hello.
HOSTNAME = "previous"
# How long a test waits for the agent to have connected: `5` seconds.
CONNECT_SECONDS = 5
# How often it looks: every `0.02` seconds.
POLL_SECONDS = 0.02
# A file of a few pieces with a short one at the end, so a `put` takes one `put` and three `append`s.
PIECES_IN_FILE = 3.5


class FakeAgent:
    """An agent on the Mac that connects to PORT, speaks nextagent.c's protocol, and keeps its files under FOLDER.

    LINES holds every request line it took, in order."""

    def __init__(self, port, folder, version=nextagent.PROTOCOL_VERSION):
        self.folder = folder
        self.lines = []
        self.socket = socket.create_connection((LOOPBACK, port))
        self.stream = self.socket.makefile("rwb")
        self.stream.write(b"hello nextagent %d %s\n" % (version, HOSTNAME.encode()))
        self.stream.flush()
        threading.Thread(target=self.serve, daemon=True).start()

    def path(self, name):
        """Where the NeXT's path NAME lies under FOLDER."""
        return os.path.join(self.folder, name.lstrip("/"))

    def answer(self, line, *parts):
        """Sends the answer LINE and the bytes of PARTS."""
        self.stream.write(line.encode() + b"\n")
        for part in parts:
            self.stream.write(part)
        self.stream.flush()

    def serve(self):
        """Answers requests until the connection ends, then closes the stream."""
        while True:
            try:
                line = self.stream.readline()
            except OSError:
                line = b""
            if not line:
                self.stream.close()
                return
            words = line.decode().split()
            self.lines.append(line.decode().rstrip("\n"))
            if words[0] == "exec":
                command = self.stream.read(int(words[2])).decode()
                begin = time.monotonic()
                done = subprocess.run(["/bin/sh", "-c", command], capture_output=True, check=False)
                real_ms = int((time.monotonic() - begin) * 1000)
                status, signal = (done.returncode, 0) if done.returncode >= 0 else (0, -done.returncode)
                self.answer("exec %d %d 0 %d 0 0 %d %d" % (status, signal, real_ms, len(done.stdout), len(done.stderr)),
                            done.stdout, done.stderr)
            elif words[0] in ("put", "append"):
                name = self.stream.read(int(words[2])).decode()
                data = self.stream.read(int(words[3]))
                with open(self.path(name), "wb" if words[0] == "put" else "ab") as file:
                    file.write(data)
                self.answer("%s %d" % (words[0], len(data)))
            elif words[0] == "get":
                name = self.stream.read(int(words[1])).decode()
                try:
                    with open(self.path(name), "rb") as file:
                        data = file.read()
                except FileNotFoundError:
                    message = os.strerror(errno.ENOENT).encode()
                    self.answer("error %d %d" % (errno.ENOENT, len(message)), message)
                    continue
                self.answer("get %d" % len(data), data)
            elif words[0] == "time":
                self.answer("time 1795430000 250000")

    def close(self):
        """Ends the connection. The shutdown wakes SERVE's read, which then ends and closes the stream; closing the
        stream here would wait for the lock that read holds."""
        try:
            self.socket.shutdown(socket.SHUT_RDWR)
        except OSError:
            pass
        self.socket.close()


class BrokerTest(unittest.TestCase):
    """The broker passes each request to the agent of the address it names and answers with what the agent gave."""

    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.control = os.path.join(self.folder.name, "control.sock")
        self.broker = nextagent.start_broker(0, self.control)
        self.port = self.broker.agent_socket.getsockname()[1]
        threading.Thread(target=self.broker.serve_forever, daemon=True).start()
        self.agent = self.connect()

    def tearDown(self):
        self.agent.close()
        self.broker.close()
        self.folder.cleanup()

    def connect(self, version=nextagent.PROTOCOL_VERSION):
        """A FakeAgent connected to the broker, once the broker lists it."""
        agent = FakeAgent(self.port, self.folder.name, version)
        deadline = time.monotonic() + CONNECT_SECONDS
        while time.monotonic() < deadline:
            if any(entry["address"] == LOOPBACK for entry in self.ask({"op": "list"})["agents"]):
                return agent
            time.sleep(POLL_SECONDS)
        return agent

    def ask(self, request):
        """The broker's answer to REQUEST."""
        return nextagent.ask(request, self.control)

    def test_the_agent_is_listed_with_its_hostname(self):
        self.assertEqual([entry["hostname"] for entry in self.ask({"op": "list"})["agents"]], [HOSTNAME])

    def test_exec_returns_output_error_and_status(self):
        execution = nextagent.run(LOOPBACK, "printf 'a\\0b'; echo oops >&2; exit 3", 10, self.control)
        self.assertEqual((execution.out, execution.err, execution.status), (b"a\0b", b"oops\n", 3))
        self.assertEqual(execution.exit_code(), 3)

    def test_a_signal_gives_the_shells_exit_code(self):
        execution = nextagent.run(LOOPBACK, "kill -9 $$", 10, self.control)
        self.assertEqual((execution.signal, execution.exit_code()), (9, 137))

    def test_a_large_put_goes_in_pieces_and_arrives_whole(self):
        data = os.urandom(int(nextagent.PIECE_BYTES * PIECES_IN_FILE))
        local = os.path.join(self.folder.name, "local.bin")
        with open(local, "wb") as file:
            file.write(data)
        self.assertEqual(nextagent.put(LOOPBACK, local, "/remote.bin", control_path=self.control), len(data))
        with open(os.path.join(self.folder.name, "remote.bin"), "rb") as file:
            self.assertEqual(file.read(), data)
        self.assertEqual([line.split()[0] for line in self.agent.lines], ["put", "append", "append", "append"])

    def test_an_empty_put_creates_an_empty_file(self):
        local = os.path.join(self.folder.name, "empty")
        open(local, "wb").close()
        self.assertEqual(nextagent.put(LOOPBACK, local, "/empty.out", control_path=self.control), 0)
        self.assertEqual(os.path.getsize(os.path.join(self.folder.name, "empty.out")), 0)

    def test_get_copies_the_file(self):
        with open(os.path.join(self.folder.name, "there.bin"), "wb") as file:
            file.write(b"\x00\xffNeXT")
        local = os.path.join(self.folder.name, "here.bin")
        self.assertEqual(nextagent.get(LOOPBACK, "/there.bin", local, self.control), 6)
        with open(local, "rb") as file:
            self.assertEqual(file.read(), b"\x00\xffNeXT")

    def test_an_error_answer_names_the_errno_and_keeps_the_connection(self):
        with self.assertRaisesRegex(nextagent.BrokerError, "errno %d" % errno.ENOENT):
            nextagent.get(LOOPBACK, "/missing", os.path.join(self.folder.name, "x"), self.control)
        self.assertEqual(nextagent.clock(LOOPBACK, self.control), 1795430000.25)

    def test_a_request_for_an_address_without_an_agent_fails(self):
        with self.assertRaisesRegex(nextagent.BrokerError, "no agent"):
            self.ask({"op": "time", "addresses": ["10.255.255.1", "10.255.255.2"]})

    def test_a_request_finds_the_agent_behind_any_of_the_pis_addresses(self):
        answer = self.ask({"op": "time", "addresses": ["10.255.255.1", LOOPBACK]})
        self.assertEqual(answer["clock"], 1795430000.25)

    def test_a_listing_without_a_broker_fails_with_a_line_and_no_traceback(self):
        error = io.StringIO()
        with mock.patch.object(nextagent, "ask", side_effect=nextagent.BrokerError("no broker")), \
                contextlib.redirect_stderr(error):
            self.assertEqual(nextagent.main(["list"]), nextagent.testloop.EXIT_FAILED)
        self.assertEqual(error.getvalue(), "no broker\n")

    def test_an_agent_that_reconnects_replaces_the_old_one(self):
        old = self.agent
        self.agent = FakeAgent(self.port, self.folder.name)
        deadline = time.monotonic() + CONNECT_SECONDS
        while not self.agent.lines and time.monotonic() < deadline:
            nextagent.clock(LOOPBACK, self.control)
            time.sleep(POLL_SECONDS)
        old.close()
        self.assertEqual(self.agent.lines[-1], "time")
        self.assertEqual(len(self.ask({"op": "list"})["agents"]), 1)

    def test_an_agent_of_another_version_is_refused(self):
        self.agent.close()
        deadline = time.monotonic() + CONNECT_SECONDS
        self.broker.forget(*self.broker.agent_at([LOOPBACK]))
        self.agent = FakeAgent(self.port, self.folder.name, nextagent.PROTOCOL_VERSION + 1)
        while time.monotonic() < deadline and not self.ask({"op": "list"})["agents"]:
            time.sleep(POLL_SECONDS)
        self.assertEqual(self.ask({"op": "list"})["agents"], [])


class ReleaseTest(unittest.TestCase):
    """The agent never reaches a release (#587): the card's check looks for its name."""

    def test_the_card_check_looks_for_the_agents_name(self):
        self.assertEqual(check_card.AGENT_MARKER, nextagent.AGENT_NAME.encode(nextagent.LINE_ENCODING))


class AnswerSecondsTest(unittest.TestCase):
    """The broker waits for an exec as long as its limit allows, and for everything else ANSWER_SECONDS."""

    def test_the_waits(self):
        self.assertEqual(nextagent.answer_seconds("exec", 10), 10 + nextagent.ANSWER_MARGIN_SECONDS)
        self.assertIsNone(nextagent.answer_seconds("exec", 0))
        self.assertEqual(nextagent.answer_seconds("get", 10), nextagent.ANSWER_SECONDS)


if __name__ == "__main__":
    unittest.main()
