#!/usr/bin/env python3
"""Tests of tcp_load.py against a web server on 127.0.0.1: how each kind of connection of the load ends at the
server, what counts as answered, refused and no answer, and when a phase holds.

    python3 tests/pi/tcp_load_test.py

Only Python's standard library is needed (docs/adr/0008).
"""

import collections
import socket
import threading
import time
import unittest
import unittest.mock

import tcp_load

# The answer the test server gives a whole request.
HTTP_ANSWER = b"HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nok"
# An answer that is not HTTP.
OTHER_ANSWER = b"SSH-2.0-not-a-web-server\r\n"
# What ends a request's header at the server: an empty line after the last field.
HEADER_END = b"\r\n\r\n"
# How a connection ended at the test server: with a whole request, closed before one, or reset.
ENDED_WITH_REQUEST = "request"
ENDED_CLOSED = "closed"
ENDED_RESET = "reset"
# The connections the test server keeps waiting before it accepts them: `16`, as the Pi's admin does.
BACKLOG = 16
# How long a test waits for the server to have seen a connection end, in seconds: `2`.
SEEN_SECONDS = 2
# How long the server's accept waits before it looks whether it is to stop, in seconds: `0.05`.
ACCEPT_POLL_SECONDS = 0.05
# The shortened waits of the tests whose server never answers, in seconds.
QUICK_SECONDS = 0.2
# The connections each phase makes in the tests: `8`, twice the clients at a time.
TEST_CONNECTIONS = 8


class Server:
    """A web server on 127.0.0.1 in threads of its own that answers each whole request with ANSWER, counts the
    connections it takes, and keeps, for each, how it ended (ENDED_*) and the bytes it gave. One that does not ACCEPT never takes a connection
    from its backlog, as a server whose every slot is taken."""

    def __init__(self, answer=HTTP_ANSWER, accept=True):
        self.answer = answer
        self.accept = accept
        self.endings = []
        self._accepted = 0
        self._lock = threading.Lock()
        self._stopped = threading.Event()
        self._socket = socket.socket()
        self._socket.bind(("127.0.0.1", 0))
        self._socket.listen(BACKLOG)
        self._socket.settimeout(ACCEPT_POLL_SECONDS)
        port = self._socket.getsockname()[1]
        self.target = tcp_load.Target(("127.0.0.1", port), "127.0.0.1:%d" % port)
        self._thread = threading.Thread(target=self._serve, name="tcp load test server", daemon=True)

    def __enter__(self):
        self._thread.start()
        return self

    def __exit__(self, *exception):
        self._stopped.set()
        self._thread.join()
        self._socket.close()

    def _serve(self):
        """Takes each connection until stopped, where it is to accept, and hands it to a thread of its own."""
        while not self._stopped.is_set():
            if not self.accept:
                time.sleep(ACCEPT_POLL_SECONDS)
                continue
            try:
                connection, _ = self._socket.accept()
            except TimeoutError:
                continue
            with self._lock:
                self._accepted += 1
            threading.Thread(target=self._handle, args=(connection,), daemon=True).start()

    def accepted(self):
        """How many connections the server has taken from its backlog so far."""
        with self._lock:
            return self._accepted

    def _handle(self, connection):
        """Reads CONNECTION until its request's header ends, it is closed or it is reset, answers a whole request, and
        keeps how it ended."""
        received = b""
        ending = ENDED_CLOSED
        with connection:
            try:
                while HEADER_END not in received:
                    piece = connection.recv(tcp_load.READ_BYTES)
                    if not piece:
                        break
                    received += piece
                else:
                    ending = ENDED_WITH_REQUEST
                    connection.sendall(self.answer)
            except ConnectionResetError:
                ending = ENDED_RESET
        with self._lock:
            self.endings.append((ending, received))

    def seen(self, count):
        """The endings once COUNT connections have ended, waiting SEEN_SECONDS at most."""
        deadline = time.monotonic() + SEEN_SECONDS
        while time.monotonic() < deadline:
            with self._lock:
                if len(self.endings) >= count:
                    return list(self.endings)
            time.sleep(ACCEPT_POLL_SECONDS)
        with self._lock:
            return list(self.endings)


def closed_target():
    """A target on 127.0.0.1 at a port nothing listens on."""
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        port = probe.getsockname()[1]
    return tcp_load.Target(("127.0.0.1", port), "127.0.0.1:%d" % port)


def result(outcomes, probe, meant=tcp_load.Outcome.DONE):
    """A PhaseResult whose connections came to OUTCOMES and whose requests after it came to PROBE, both dicts."""
    return tcp_load.PhaseResult("a phase", meant, collections.Counter(outcomes), collections.Counter(probe))


class ConnectionTest(unittest.TestCase):
    """Each kind of connection ends at the server as it is meant to."""

    def test_a_whole_request_is_answered_and_read_to_its_end(self):
        with Server() as server:
            self.assertEqual(tcp_load.ask(server.target), tcp_load.Outcome.ANSWERED)
            self.assertEqual(server.seen(1), [(ENDED_WITH_REQUEST, tcp_load.whole_request(server.target))])

    def test_a_reset_request_sends_its_header_cut_off_and_resets(self):
        with Server() as server:
            self.assertEqual(tcp_load.reset_request(server.target), tcp_load.Outcome.DONE)
            [(ending, received)] = server.seen(1)
        self.assertEqual(ending, ENDED_RESET)
        self.assertEqual(received, tcp_load.cut_request(server.target))
        self.assertNotIn(HEADER_END, received)

    def test_a_reset_handshake_resets_with_nothing_sent(self):
        with Server() as server:
            self.assertEqual(tcp_load.reset_handshake(server.target), tcp_load.Outcome.DONE)
            self.assertEqual(server.seen(1), [(ENDED_RESET, b"")])

    def test_an_abandoned_handshake_sends_the_server_nothing(self):
        """The client's system resets the connection the server's system had begun, or, where the handshake finished
        before the close, closes it with nothing sent. A whole request after it tells when the server has taken
        everything before it, as it takes connections in their order."""
        with Server() as server:
            self.assertEqual(tcp_load.abandoned_handshake(server.target), tcp_load.Outcome.DONE)
            self.assertEqual(tcp_load.ask(server.target), tcp_load.Outcome.ANSWERED)
            endings = server.seen(server.accepted())
        request = (ENDED_WITH_REQUEST, tcp_load.whole_request(server.target))
        self.assertIn(request, endings)
        others = [ending for ending in endings if ending != request]
        self.assertEqual(len(others), len(endings) - 1)
        self.assertTrue(all(ending != ENDED_WITH_REQUEST and received == b"" for ending, received in others), others)

    def test_a_port_nothing_listens_on_refuses_every_connection_that_waits_for_it(self):
        target = closed_target()
        for connect in (tcp_load.ask, tcp_load.reset_request, tcp_load.reset_handshake):
            self.assertEqual(connect(target), tcp_load.Outcome.REFUSED, connect.__name__)

    def test_an_answer_that_is_not_http_is_no_answer(self):
        with Server(answer=OTHER_ANSWER) as server:
            self.assertEqual(tcp_load.ask(server.target), tcp_load.Outcome.NO_ANSWER)

    def test_a_server_that_takes_no_connection_gives_no_answer(self):
        with unittest.mock.patch.object(tcp_load, "ANSWER_SECONDS", QUICK_SECONDS), Server(accept=False) as server:
            self.assertEqual(tcp_load.ask(server.target), tcp_load.Outcome.NO_ANSWER)


class PhaseTest(unittest.TestCase):
    """A phase holds only where every connection came to its outcome and every request after it was answered."""

    def test_a_server_that_keeps_up_holds_every_phase(self):
        with unittest.mock.patch.object(tcp_load, "SETTLE_SECONDS", 0), Server() as server:
            results = tcp_load.run(server.target, connections=TEST_CONNECTIONS)
        self.assertEqual([phase.name for phase in results], [name for name, _, _ in tcp_load.PHASES])
        for phase in results:
            self.assertTrue(tcp_load.held(phase), tcp_load.result_text(phase))
            self.assertEqual(sum(phase.outcomes.values()), TEST_CONNECTIONS)
            self.assertEqual(phase.probe, collections.Counter({tcp_load.Outcome.ANSWERED: tcp_load.PROBE_REQUESTS}))

    def test_the_requests_after_a_phase_wait_for_the_server_to_handle_it(self):
        """The probe begins SETTLE_SECONDS after the last connection of the phase is done for its client."""
        done = []
        probed = []

        def connect(_target):
            done.append(time.monotonic())
            return tcp_load.Outcome.DONE

        def probe(_target):
            probed.append(time.monotonic())
            return collections.Counter()

        with unittest.mock.patch.object(tcp_load, "SETTLE_SECONDS", QUICK_SECONDS), \
                unittest.mock.patch.object(tcp_load, "probe", probe):
            tcp_load.run_phase(closed_target(), "a phase", connect, tcp_load.Outcome.DONE, TEST_CONNECTIONS)
        self.assertEqual(len(probed), 1)
        self.assertGreaterEqual(probed[0] - max(done), QUICK_SECONDS)

    def test_one_refused_connection_fails_the_phase(self):
        self.assertTrue(tcp_load.held(result({tcp_load.Outcome.DONE: 3}, {tcp_load.Outcome.ANSWERED: 2})))
        self.assertFalse(tcp_load.held(result({tcp_load.Outcome.DONE: 2, tcp_load.Outcome.REFUSED: 1},
                                              {tcp_load.Outcome.ANSWERED: 2})))

    def test_one_request_after_the_phase_without_an_answer_fails_it(self):
        self.assertFalse(tcp_load.held(result({tcp_load.Outcome.DONE: 3},
                                              {tcp_load.Outcome.ANSWERED: 1, tcp_load.Outcome.NO_ANSWER: 1})))

    def test_a_phase_is_printed_with_every_outcome_that_is_not_the_one_meant(self):
        phase = result({tcp_load.Outcome.DONE: 97, tcp_load.Outcome.REFUSED: 2, tcp_load.Outcome.NO_ANSWER: 1},
                       {tcp_load.Outcome.ANSWERED: 20})
        self.assertEqual(tcp_load.result_text(phase),
                         "a phase 97/100 done, 2 refused, 1 no answer, then 20/20 answered")


if __name__ == "__main__":
    unittest.main()
