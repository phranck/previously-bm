"""Loads a web server with the connections a port scan and broken clients make, and asks after each kind whether it
still answers every request.

A library for checks.py's tcp check, with no command line of its own. A load runs the phases of PHASES in their
order. Each makes PHASE_CONNECTIONS connections, PARALLEL_CLIENTS at a time, and is followed, once the server has had
SETTLE_SECONDS to handle them, by PROBE_REQUESTS whole requests one after the other (probe()):

    requests              whole requests, each answered and read to its end
    reset requests        a request whose header is cut off before its end, and the connection reset
    reset handshakes      the connection reset as soon as it is made
    abandoned handshakes  a connection begun and closed before it is made, so that the client's system answers the
                          server's SYN/ACK with a RST, as it does after a SYN scan

A phase holds where every one of its connections came to the outcome it is meant to have and every request after it
was answered (held()). A connection is reset by closing it with SO_LINGER set to 0 seconds (RESET_LINGER). Only
Python's standard library is needed (docs/adr/0008).
"""

import collections
import dataclasses
import enum
import errno
import socket
import struct
import time
from concurrent.futures import ThreadPoolExecutor

# A whole request for the server's start page, with the server's name as its Host. It asks the server to close the
# connection once it has answered, so an answer is read to the connection's end.
REQUEST = "GET / HTTP/1.1\r\nHost: %s\r\nConnection: close\r\n\r\n"
# What ends a request's header: an empty line. A request without it is one the server cannot answer yet.
HEADER_END = "\r\n"
# What an answer begins with: an HTTP/1.x status line.
ANSWER_PREFIX = b"HTTP/1."
# How long a connection may take to be made, in seconds: `5`.
CONNECT_SECONDS = 5
# How long an answer may take from the request to the connection's end, in seconds: `20`, as a Pi whose emulator
# never waits answers slowly (#205).
ANSWER_SECONDS = 20
# The bytes one read of an answer takes at most: `4096`.
READ_BYTES = 4096
# The connections each phase makes: `100`.
PHASE_CONNECTIONS = 100
# The connections a phase keeps open at the same time: `4`, fewer than the `6` the Pi's admin keeps for one address
# (kConnectionsPerSource in interface/admin-frame/connection_table.hpp) and the `16` its listening socket keeps waiting
# (kAdminBacklog in boards/raspberry-pi/admin/circle_peer.hpp), so a server that keeps up refuses none of them.
PARALLEL_CLIENTS = 4
# The whole requests after each phase, one after the other, every one of which has to be answered: `20`.
PROBE_REQUESTS = 20
# How long the server gets after a phase before the requests that ask whether it still answers, in seconds: `4`. A
# phase ends for its client once the client is done with its last connection, which the server may not have handled
# yet: the client of an abandoned handshake is done as soon as its SYN is on its way. A connection of the server's
# whose SYN/ACK the client's system did not reset waits for the SYN/ACK's first repeat, 3 s later (INITIAL_RTO in
# Circle's lib/net/retranstimeoutcalc.cpp), and the client's reset of that.
SETTLE_SECONDS = 4
# SO_LINGER on with a time of 0 seconds, as `struct linger`: close() then resets the connection rather than closing it.
RESET_LINGER = struct.pack("ii", 1, 0)
# What a non-blocking connect() gives where the connection is begun: in progress, or already made, as on 127.0.0.1.
BEGUN = (0, errno.EINPROGRESS)


class Outcome(enum.Enum):
    """What came of one connection of the load."""

    ANSWERED = "answered"  # a whole request, answered with a status line, and the answer read to its end
    DONE = "done"  # a connection to be reset or abandoned, made or begun as it was meant to be
    REFUSED = "refused"  # the server answered the connection's SYN with a RST
    NO_ANSWER = "no answer"  # the connection or the answer did not come in time, broke off, or was not HTTP


@dataclasses.dataclass(frozen=True)
class Target:
    """The server a load is made on.

    address: the (address, port) the connections go to, an IPv6 address without brackets.
    name: the server's name as a request's Host gives it, with its port where it is not HTTP's own."""

    address: tuple
    name: str


@dataclasses.dataclass(frozen=True)
class PhaseResult:
    """What one phase of a load came to.

    name: the phase's name in PHASES.
    meant: the outcome each of its connections is meant to have.
    outcomes: how many of its connections came to each outcome.
    probe: how many of the requests after it came to each outcome; every one has to be ANSWERED."""

    name: str
    meant: Outcome
    outcomes: collections.Counter
    probe: collections.Counter


def whole_request(target):
    """The bytes of a whole request (REQUEST) to TARGET."""
    return (REQUEST % target.name).encode("ascii")


def cut_request(target):
    """The bytes of a whole request to TARGET without the empty line that ends its header, which the server cannot
    answer yet."""
    return whole_request(target)[:-len(HEADER_END)]


def read_to_end(connection, deadline):
    """The bytes CONNECTION gives until the server closes it. Raises TimeoutError where the monotonic time DEADLINE
    passes first, and OSError where the connection breaks off."""
    pieces = []
    while True:
        left = deadline - time.monotonic()
        if left <= 0:
            raise TimeoutError("the answer did not end in time")
        connection.settimeout(left)
        piece = connection.recv(READ_BYTES)
        if not piece:
            return b"".join(pieces)
        pieces.append(piece)


def reset(connection):
    """Has CONNECTION reset rather than closed when it is closed (RESET_LINGER)."""
    connection.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, RESET_LINGER)


def ask(target):
    """Sends TARGET a whole request and reads the answer to its end within ANSWER_SECONDS. ANSWERED where the answer
    begins with ANSWER_PREFIX, REFUSED where the server refuses the connection, NO_ANSWER otherwise."""
    try:
        with socket.create_connection(target.address, timeout=CONNECT_SECONDS) as connection:
            connection.sendall(whole_request(target))
            answer = read_to_end(connection, time.monotonic() + ANSWER_SECONDS)
    except ConnectionRefusedError:
        return Outcome.REFUSED
    except OSError:
        return Outcome.NO_ANSWER
    return Outcome.ANSWERED if answer.startswith(ANSWER_PREFIX) else Outcome.NO_ANSWER


def reset_request(target):
    """Sends TARGET a request whose header is cut off (cut_request()) and resets the connection. DONE where the
    connection was made, REFUSED where the server refuses it, NO_ANSWER where it is not made in time."""
    try:
        with socket.create_connection(target.address, timeout=CONNECT_SECONDS) as connection:
            connection.sendall(cut_request(target))
            reset(connection)
    except ConnectionRefusedError:
        return Outcome.REFUSED
    except OSError:
        return Outcome.NO_ANSWER
    return Outcome.DONE


def reset_handshake(target):
    """Makes a connection to TARGET and resets it at once. DONE where the connection was made, REFUSED where the
    server refuses it, NO_ANSWER where it is not made in time."""
    try:
        with socket.create_connection(target.address, timeout=CONNECT_SECONDS) as connection:
            reset(connection)
    except ConnectionRefusedError:
        return Outcome.REFUSED
    except OSError:
        return Outcome.NO_ANSWER
    return Outcome.DONE


def abandoned_handshake(target):
    """Begins a connection to TARGET and closes it at once, before it is made: the SYN goes out, and the client's
    system, which has forgotten the connection by the time the server's SYN/ACK comes, answers that with a RST. On a
    link as fast as 127.0.0.1's, or with the client held up for a millisecond, the handshake can finish before the
    close, which then ends a made connection with nothing sent. Either way no byte reaches the server. DONE where the
    connection was begun (BEGUN), REFUSED where the system reports a refusal at once, NO_ANSWER otherwise. A server
    that refuses the connection is not told apart from one that takes it, as the refusal comes after the close."""
    family = socket.AF_INET6 if ":" in target.address[0] else socket.AF_INET
    with socket.socket(family, socket.SOCK_STREAM) as connection:
        connection.setblocking(False)
        error = connection.connect_ex(target.address)
    if error in BEGUN:
        return Outcome.DONE
    return Outcome.REFUSED if error == errno.ECONNREFUSED else Outcome.NO_ANSWER


# The phases of a load, in their order: each one's name, what each of its connections does, and the outcome each is
# meant to have.
PHASES = (
    ("requests", ask, Outcome.ANSWERED),
    ("reset requests", reset_request, Outcome.DONE),
    ("reset handshakes", reset_handshake, Outcome.DONE),
    ("abandoned handshakes", abandoned_handshake, Outcome.DONE),
)


def probe(target, requests=PROBE_REQUESTS):
    """Sends TARGET REQUESTS whole requests one after the other (ask()) and counts their outcomes."""
    return collections.Counter(ask(target) for _ in range(requests))


def run_phase(target, name, connect, meant, connections=PHASE_CONNECTIONS):
    """Runs the phase NAME on TARGET: CONNECTIONS connections made by CONNECT, PARALLEL_CLIENTS at a time, each meant
    to come to MEANT, then, SETTLE_SECONDS later, probe(). Returns its PhaseResult."""
    with ThreadPoolExecutor(max_workers=PARALLEL_CLIENTS) as clients:
        outcomes = collections.Counter(clients.map(lambda _: connect(target), range(connections)))
    time.sleep(SETTLE_SECONDS)
    return PhaseResult(name, meant, outcomes, probe(target))


def run(target, phases=PHASES, connections=PHASE_CONNECTIONS):
    """Runs each of PHASES on TARGET in their order, CONNECTIONS connections each (run_phase()), and returns their
    PhaseResults. Every phase runs, whether the one before held or not."""
    return [run_phase(target, name, connect, meant, connections) for name, connect, meant in phases]


def held(result):
    """Whether the phase of RESULT, a PhaseResult, held: every one of its connections came to the outcome it is meant
    to have, and every request after it was answered."""
    return set(result.outcomes) <= {result.meant} and set(result.probe) <= {Outcome.ANSWERED}


def counts_text(counter, meant):
    """COUNTER, outcomes counted, as `100/100 answered`, with every other outcome after it: `97/100 done, 3 refused`."""
    others = ["%d %s" % (counter[outcome], outcome.value)
              for outcome in Outcome if outcome != meant and counter[outcome]]
    return ", ".join(["%d/%d %s" % (counter[meant], sum(counter.values()), meant.value)] + others)


def result_text(result):
    """RESULT, a PhaseResult, as a check prints it: `reset handshakes 100/100 done, then 20/20 answered`."""
    return "%s %s, then %s" % (result.name, counts_text(result.outcomes, result.meant),
                               counts_text(result.probe, Outcome.ANSWERED))
