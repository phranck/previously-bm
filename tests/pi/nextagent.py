#!/usr/bin/env python3
"""Runs commands and moves files inside NeXTSTEP on the test Pis, through the agent `nextagent/nextagent.c`.

    python3 tests/pi/nextagent.py broker
    python3 tests/pi/nextagent.py list
    python3 tests/pi/nextagent.py --who NAME exec HOST [--seconds N] COMMAND
    python3 tests/pi/nextagent.py --who NAME put HOST LOCAL REMOTE [--mode 644]
    python3 tests/pi/nextagent.py --who NAME get HOST REMOTE LOCAL
    python3 tests/pi/nextagent.py --who NAME time HOST

The agent runs inside NeXTSTEP, started by `/etc/rc.local`, and connects out to the Mac over SLiRP, because the Pi
forwards no port into the NeXT. `broker` waits for those connections on AGENT_PORT and keeps one per Pi, known by the
address it connected from. A request names all of the Pi's IPv4 addresses, because a Pi on Ethernet and Wi-Fi has two.
Every other command asks the broker through the Unix socket CONTROL_PATH, one request a connection, so several
sessions can use the agents side by side while the broker sends each Pi one request at a time.

A command that reaches a Pi needs the Pi's lease in `tests/pi/pilock.py`, as `testloop.py` does: run it under
`pilock.py run` with `--who NAME`. `exec` prints the command's output and error as they are and exits with its exit
status; the times go to stderr. Only Python's standard library is needed (docs/adr/0008).
"""

import argparse
import base64
import json
import os
import socket
import sys
import threading
import time

import testloop

# The protocol version the agent's hello names and the broker accepts: `1`, as `PROTOCOL_VERSION` in nextagent.c.
PROTOCOL_VERSION = 1
# The first word of the agent's hello line.
HELLO_WORD = "hello"
# The second, which names the program.
AGENT_NAME = "nextagent"
# The port on the Mac the agents connect to: `47600`. `/etc/rc.local` on the test image starts the agent with it.
AGENT_PORT = 47600
# The Unix socket the broker answers this tool's other commands on.
CONTROL_PATH = "/tmp/nextagent-broker.sock"
# The longest line the agent sends or takes: `256` bytes, as `LINE_BYTES` in nextagent.c.
LINE_BYTES = 256
# The most bytes one `put` or `append` carries: `262144` (256 KiB). A larger file goes as one `put` and then
# `append`s, each sent only once the one before was answered, because the Pi acknowledges data before the NeXT has
# read it and holds all of it meanwhile (#589).
PIECE_BYTES = 262144
# The mode a `put` gives a file when the command line names none: `644`, in octal as `chmod` takes it.
DEFAULT_MODE = "644"
# How long `exec` lets a command run when the command line names no limit: `600` seconds. `0` means no limit.
DEFAULT_EXEC_SECONDS = 600
# How much longer than a command's own limit the broker waits for the agent's answer, for the agent to kill the
# command and send what it collected: `30` seconds, beyond the agent's `DRAIN_SECONDS` of `5`.
ANSWER_MARGIN_SECONDS = 30
# How long the broker waits for any other answer: `600` seconds, for a `get` of tens of megabytes at the pace the Pi
# manages while the NeXT reads (#590).
ANSWER_SECONDS = 600
# How long a new connection gets to send its hello line: `30` seconds.
HELLO_SECONDS = 30
# The exit code of `exec` when the agent could not run the command or the broker could not reach it: `125`, below the
# shell's own `126` and `127`.
EXIT_NO_RUN = 125
# The exit code the shell gives a command a signal ended: `128` plus the signal.
SIGNAL_EXIT_BASE = 128
# The text encoding of the lines and of paths on the NeXT, which knows no Unicode.
LINE_ENCODING = "latin-1"
# Microseconds in a second, for the agent's `time` answer: `1000000`.
MICROSECONDS_PER_SECOND = 1_000_000


class AgentError(Exception):
    """A request the agent answered with `error ERRNO LENGTH`: ERRNO is the NeXT's `errno`, MESSAGE what failed."""

    def __init__(self, errno_value, message):
        super().__init__("the NeXT answered errno %d: %s" % (errno_value, message))
        self.errno_value = errno_value
        self.message = message


class ProtocolError(Exception):
    """An answer the protocol does not allow, or a connection that ended in the middle of one."""


class BrokerError(Exception):
    """A request the broker could not carry out, such as one for a Pi whose agent is not connected."""


class Execution:
    """What `exec` reports about a command that ran on the NeXT.

    STATUS is its exit status, `0` to `255`, and SIGNAL the signal that ended it, `0` where none did. TIMED_OUT says
    whether the agent killed it at its time limit. REAL_MS, USER_MS and SYSTEM_MS are its wall clock time and its CPU
    time in user and system mode, in milliseconds of the NeXT's clock. OUT and ERR are its output and its error as
    bytes, each cut at the agent's `OUTPUT_LIMIT_BYTES` of 8 MiB."""

    def __init__(self, status, signal, timed_out, real_ms, user_ms, system_ms, out, err):
        self.status = status
        self.signal = signal
        self.timed_out = timed_out
        self.real_ms = real_ms
        self.user_ms = user_ms
        self.system_ms = system_ms
        self.out = out
        self.err = err

    def exit_code(self):
        """The exit code a shell would give: the signal's `SIGNAL_EXIT_BASE` code where a signal ended it, its own
        status otherwise."""
        return SIGNAL_EXIT_BASE + self.signal if self.signal else self.status

    def as_json(self):
        """The fields as a dict for the broker's answer, the output and the error in base64."""
        return {"status": self.status, "signal": self.signal, "timed_out": self.timed_out, "real_ms": self.real_ms,
                "user_ms": self.user_ms, "system_ms": self.system_ms,
                "out": base64.b64encode(self.out).decode("ascii"), "err": base64.b64encode(self.err).decode("ascii")}

    @classmethod
    def from_json(cls, fields):
        """The Execution as_json() described."""
        return cls(fields["status"], fields["signal"], fields["timed_out"], fields["real_ms"], fields["user_ms"],
                   fields["system_ms"], base64.b64decode(fields["out"]), base64.b64decode(fields["err"]))


class AgentConnection:
    """One agent's connection, spoken to in the agent's protocol (nextagent.c). Not safe for two threads at once.

    STREAM is the connection as a buffered binary file, as `socket.makefile("rwb")` gives it."""

    def __init__(self, stream):
        self.stream = stream

    def read_line(self):
        """The next line, without its newline, as words. Raises ProtocolError where the connection ended or the line
        is longer than LINE_BYTES."""
        line = self.stream.readline(LINE_BYTES)
        if not line.endswith(b"\n"):
            raise ProtocolError("the connection ended or sent a line longer than %d bytes: %r" % (LINE_BYTES, line))
        return line[:-1].decode(LINE_ENCODING).split(" ")

    def read_bytes(self, length):
        """Exactly LENGTH bytes. Raises ProtocolError where the connection ends before them."""
        data = self.stream.read(length)
        if len(data) != length:
            raise ProtocolError("the connection ended after %d of %d bytes" % (len(data), length))
        return data

    def hello(self):
        """Reads the agent's hello line and returns the NeXT's host name. Raises ProtocolError for a line that is no
        hello or names another PROTOCOL_VERSION."""
        words = self.read_line()
        if len(words) != 4 or words[:2] != [HELLO_WORD, AGENT_NAME]:
            raise ProtocolError("not an agent's hello: %r" % " ".join(words))
        if words[2] != str(PROTOCOL_VERSION):
            raise ProtocolError("the agent speaks version %s, this broker %d" % (words[2], PROTOCOL_VERSION))
        return words[3]

    def send(self, line, *parts):
        """Sends the request LINE, its newline added, and the bytes of PARTS after it."""
        self.stream.write(line.encode(LINE_ENCODING) + b"\n")
        for part in parts:
            self.stream.write(part)
        self.stream.flush()

    def answer(self, word, count):
        """The numbers of the answer line that starts with WORD and has COUNT numbers after it. Raises AgentError for
        an `error` answer and ProtocolError for any other line."""
        words = self.read_line()
        if words[0] == "error" and len(words) == 3:
            errno_value, length = int(words[1]), int(words[2])
            raise AgentError(errno_value, self.read_bytes(length).decode(LINE_ENCODING))
        if words[0] != word or len(words) != count + 1:
            raise ProtocolError("expected %s with %d numbers, got %r" % (word, count, " ".join(words)))
        return [int(number) for number in words[1:]]

    def run(self, command, seconds):
        """Runs COMMAND with `/bin/sh -c` on the NeXT, killed after SECONDS where they are above `0`, and returns its
        Execution."""
        data = command.encode(LINE_ENCODING)
        self.send("exec %d %d" % (seconds, len(data)), data)
        status, signal, timed_out, real_ms, user_ms, system_ms, out_length, err_length = self.answer("exec", 8)
        out = self.read_bytes(out_length)
        err = self.read_bytes(err_length)
        return Execution(status, signal, bool(timed_out), real_ms, user_ms, system_ms, out, err)

    def write(self, path, data, mode):
        """Writes DATA to the NeXT's file PATH with the octal MODE, replacing it, PIECE_BYTES at a time."""
        name = path.encode(LINE_ENCODING)
        for start in range(0, max(len(data), 1), PIECE_BYTES):
            piece = data[start:start + PIECE_BYTES]
            word = "put" if start == 0 else "append"
            self.send("%s %s %d %d" % (word, mode, len(name), len(piece)), name, piece)
            (written,) = self.answer(word, 1)
            if written != len(piece):
                raise ProtocolError("%s of %d bytes answered %d" % (word, len(piece), written))

    def read(self, path):
        """The bytes of the NeXT's file PATH."""
        name = path.encode(LINE_ENCODING)
        self.send("get %d" % len(name), name)
        (length,) = self.answer("get", 1)
        return self.read_bytes(length)

    def clock(self):
        """The NeXT's clock, in seconds since 1970 with microseconds."""
        self.send("time")
        seconds, microseconds = self.answer("time", 2)
        return seconds + microseconds / MICROSECONDS_PER_SECOND


def answer_seconds(operation, seconds):
    """How long the broker waits for the agent's answer to OPERATION: an `exec` limited to SECONDS gets them and
    ANSWER_MARGIN_SECONDS, an `exec` without a limit (SECONDS `0`) waits as long as it runs (None), and every other
    operation gets ANSWER_SECONDS."""
    if operation != "exec":
        return ANSWER_SECONDS
    return seconds + ANSWER_MARGIN_SECONDS if seconds > 0 else None


class Agent:
    """A connected agent as the broker keeps it: its CONNECTION, the SOCKET under it, the NeXT's HOSTNAME, and when
    it connected, in seconds since 1970. LOCK lets one request at a time use it."""

    def __init__(self, sock, hostname):
        self.socket = sock
        self.connection = AgentConnection(sock.makefile("rwb"))
        self.hostname = hostname
        self.connected_at = time.time()
        self.lock = threading.Lock()

    def close(self):
        """Closes the connection; a request on it after this fails."""
        try:
            self.socket.close()
        except OSError:
            pass


class Broker:
    """Keeps the agents' connections, one per Pi address, and carries out the requests of this tool's commands.

    AGENT_SOCKET listens for agents and CONTROL_SOCKET, a Unix socket, for requests. An agent that connects again
    from the same address, as after a reboot, replaces the one before."""

    def __init__(self, agent_socket, control_socket):
        self.agent_socket = agent_socket
        self.control_socket = control_socket
        self.agents = {}
        self.agents_lock = threading.Lock()

    def serve_forever(self):
        """Accepts agents on a thread of its own and requests on this one, each request on a thread of its own, until
        close() closes the sockets."""
        threading.Thread(target=self.accept_agents, name="agents", daemon=True).start()
        while True:
            try:
                client, _ = self.control_socket.accept()
            except OSError:
                return
            threading.Thread(target=self.serve_client, args=(client,), name="client", daemon=True).start()

    def accept_agents(self):
        """Accepts each agent, reads its hello and keeps it under its address."""
        while True:
            try:
                sock, peer = self.agent_socket.accept()
            except OSError:
                return
            threading.Thread(target=self.welcome, args=(sock, peer[0]), name="hello %s" % peer[0],
                             daemon=True).start()

    def welcome(self, sock, address):
        """Reads the hello of the agent on SOCK from ADDRESS and keeps it, closing one it replaces."""
        sock.settimeout(HELLO_SECONDS)
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_KEEPALIVE, 1)
        agent = Agent(sock, "")
        try:
            agent.hostname = agent.connection.hello()
        except (OSError, ProtocolError, ValueError) as error:
            print("%s: no agent: %s" % (address, error), file=sys.stderr, flush=True)
            agent.close()
            return
        sock.settimeout(None)
        with self.agents_lock:
            old = self.agents.get(address)
            self.agents[address] = agent
        if old is not None:
            old.close()
        print("%s: agent on %s connected" % (address, agent.hostname), flush=True)

    def close(self):
        """Stops taking agents and requests, and closes every agent's connection."""
        self.agent_socket.close()
        self.control_socket.close()
        with self.agents_lock:
            agents, self.agents = list(self.agents.values()), {}
        for agent in agents:
            agent.close()

    def agent_at(self, addresses):
        """The first of ADDRESSES, the Pi's addresses, an agent is connected from, and that agent, as a pair. A Pi on
        Ethernet and Wi-Fi at once has two, and its agent connects from the one the Pi routes the NeXT's traffic
        through. Raises BrokerError where no agent is connected from any of them."""
        with self.agents_lock:
            for address in addresses:
                agent = self.agents.get(address)
                if agent is not None:
                    return address, agent
        raise BrokerError("no agent is connected from %s" % " or ".join(addresses))

    def forget(self, address, agent):
        """Drops AGENT, whose connection broke, unless another has replaced it already."""
        with self.agents_lock:
            if self.agents.get(address) is agent:
                del self.agents[address]
        agent.close()

    def listing(self):
        """The connected agents as a list of dicts: address, the NeXT's host name, and when it connected."""
        with self.agents_lock:
            return [{"address": address, "hostname": agent.hostname, "connected_at": agent.connected_at}
                    for address, agent in sorted(self.agents.items())]

    def carry_out(self, request):
        """The answer, a dict, to REQUEST, a dict with `op` and the fields that operation needs: every operation but
        `list` names the Pi by `addresses`, its IPv4 addresses (addresses_of())."""
        operation = request.get("op")
        if operation == "list":
            return {"agents": self.listing()}
        address, agent = self.agent_at(request["addresses"])
        seconds = request.get("seconds", 0)
        with agent.lock:
            agent.socket.settimeout(answer_seconds(operation, seconds))
            try:
                if operation == "exec":
                    return {"execution": agent.connection.run(request["command"], seconds).as_json()}
                if operation == "put":
                    with open(request["local"], "rb") as local:
                        data = local.read()
                    agent.connection.write(request["remote"], data, request.get("mode", DEFAULT_MODE))
                    return {"bytes": len(data)}
                if operation == "get":
                    data = agent.connection.read(request["remote"])
                    with open(request["local"], "wb") as local:
                        local.write(data)
                    return {"bytes": len(data)}
                if operation == "time":
                    return {"clock": agent.connection.clock()}
            except (OSError, ProtocolError) as error:
                self.forget(address, agent)
                raise BrokerError("the agent at %s broke off: %s" % (address, error)) from error
        raise BrokerError("unknown operation %r" % operation)

    def serve_client(self, client):
        """Reads one JSON request line from CLIENT and answers it with one JSON line, `ok` saying whether it
        succeeded and `error` why not."""
        with client, client.makefile("rwb") as stream:
            try:
                answer = dict(self.carry_out(json.loads(stream.readline())), ok=True)
            except AgentError as error:
                answer = {"ok": False, "error": str(error), "errno": error.errno_value}
            except (BrokerError, KeyError, ValueError, OSError) as error:
                answer = {"ok": False, "error": str(error)}
            try:
                stream.write(json.dumps(answer).encode() + b"\n")
                stream.flush()
            except OSError:
                pass


def ask(request, control_path=CONTROL_PATH):
    """Sends REQUEST, a dict, to the broker at CONTROL_PATH and returns its answer. Raises BrokerError where the
    broker does not run or the request failed."""
    try:
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as client:
            client.connect(control_path)
            with client.makefile("rwb") as stream:
                stream.write(json.dumps(request).encode() + b"\n")
                stream.flush()
                line = stream.readline()
    except OSError as error:
        raise BrokerError("the broker at %s does not answer: %s; start it with `nextagent.py broker`"
                          % (control_path, error)) from error
    if not line:
        raise BrokerError("the broker closed without an answer")
    answer = json.loads(line)
    if not answer.pop("ok"):
        raise BrokerError(answer["error"])
    return answer


def addresses_of(host):
    """The IPv4 addresses the Pi HOST may connect from, each once, in the order the resolver gives them. Raises
    BrokerError where it has none."""
    found = []
    for address, _ in testloop.addresses(host):
        if ":" not in address and address not in found:
            found.append(address)
    if not found:
        raise BrokerError("%s has no IPv4 address" % host)
    return found


def run(host, command, seconds=DEFAULT_EXEC_SECONDS, control_path=CONTROL_PATH):
    """Runs COMMAND on the NeXT of the Pi HOST and returns its Execution."""
    answer = ask({"op": "exec", "addresses": addresses_of(host), "command": command, "seconds": seconds}, control_path)
    return Execution.from_json(answer["execution"])


def put(host, local, remote, mode=DEFAULT_MODE, control_path=CONTROL_PATH):
    """Copies the Mac's file LOCAL to REMOTE on the NeXT of the Pi HOST with the octal MODE; returns its bytes."""
    request = {"op": "put", "addresses": addresses_of(host), "local": os.path.abspath(local), "remote": remote,
               "mode": mode}
    return ask(request, control_path)["bytes"]


def get(host, remote, local, control_path=CONTROL_PATH):
    """Copies REMOTE on the NeXT of the Pi HOST to the Mac's file LOCAL; returns its bytes."""
    request = {"op": "get", "addresses": addresses_of(host), "remote": remote, "local": os.path.abspath(local)}
    return ask(request, control_path)["bytes"]


def clock(host, control_path=CONTROL_PATH):
    """The clock of the NeXT on the Pi HOST, in seconds since 1970."""
    return ask({"op": "time", "addresses": addresses_of(host)}, control_path)["clock"]


def start_broker(agent_port=AGENT_PORT, control_path=CONTROL_PATH):
    """A Broker listening for agents on AGENT_PORT on every address of the Mac and for requests at CONTROL_PATH,
    which it takes over from a broker that is gone."""
    agent_socket = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    agent_socket.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    agent_socket.bind(("0.0.0.0", agent_port))
    agent_socket.listen()
    if os.path.exists(control_path):
        os.unlink(control_path)
    control_socket = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    control_socket.bind(control_path)
    control_socket.listen()
    return Broker(agent_socket, control_socket)


def parse(arguments):
    """The command line's arguments as an argparse namespace."""
    parser = argparse.ArgumentParser(prog="nextagent.py", description=__doc__.split("\n\n")[0])
    parser.add_argument(testloop.WHO_OPTION, dest="who", help="the session that holds the Pi's lease in pilock.py")
    commands = parser.add_subparsers(dest="command", required=True)
    broker = commands.add_parser("broker", help="keep the agents' connections")
    broker.add_argument("--port", type=int, default=AGENT_PORT)
    commands.add_parser("list", help="the connected agents")
    execute = commands.add_parser("exec", help="run a command on a Pi's NeXT")
    execute.add_argument("host")
    execute.add_argument("--seconds", type=int, default=DEFAULT_EXEC_SECONDS)
    execute.add_argument("command_line", metavar="COMMAND")
    send = commands.add_parser("put", help="copy a file to a Pi's NeXT")
    send.add_argument("host")
    send.add_argument("local")
    send.add_argument("remote")
    send.add_argument("--mode", default=DEFAULT_MODE)
    fetch = commands.add_parser("get", help="copy a file from a Pi's NeXT")
    fetch.add_argument("host")
    fetch.add_argument("remote")
    fetch.add_argument("local")
    when = commands.add_parser("time", help="a Pi's NeXT's clock")
    when.add_argument("host")
    return parser.parse_args(arguments)


def main(arguments):
    """Carries out the command line ARGUMENTS and returns the exit code."""
    options = parse(arguments)
    if options.command == "broker":
        start_broker(options.port).serve_forever()
    if options.command == "list":
        try:
            agents = ask({"op": "list"})["agents"]
        except BrokerError as error:
            print(error, file=sys.stderr)
            return testloop.EXIT_FAILED
        for agent in agents:
            print("%s %s since %s" % (agent["address"], agent["hostname"],
                                      time.strftime("%H:%M:%S", time.localtime(agent["connected_at"]))))
        return testloop.EXIT_OK
    try:
        testloop.require_lease(options.host, options.who)
    except testloop.NoLease as error:
        print(error, file=sys.stderr)
        return error.exit_code
    try:
        if options.command == "exec":
            execution = run(options.host, options.command_line, options.seconds)
            sys.stdout.buffer.write(execution.out)
            sys.stdout.flush()
            sys.stderr.buffer.write(execution.err)
            print("status %d signal %d%s, real %d ms, user %d ms, system %d ms"
                  % (execution.status, execution.signal, ", timed out" if execution.timed_out else "",
                     execution.real_ms, execution.user_ms, execution.system_ms), file=sys.stderr)
            return execution.exit_code()
        if options.command == "put":
            print("%d bytes" % put(options.host, options.local, options.remote, options.mode))
        elif options.command == "get":
            print("%d bytes" % get(options.host, options.remote, options.local))
        elif options.command == "time":
            print("%.6f" % clock(options.host))
    except BrokerError as error:
        print(error, file=sys.stderr)
        return EXIT_NO_RUN if options.command == "exec" else testloop.EXIT_FAILED
    return testloop.EXIT_OK


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
