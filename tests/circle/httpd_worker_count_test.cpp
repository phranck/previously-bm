//
// httpd_worker_count_test.cpp
//
// Tests of how many connections Circle's CHTTPDaemon serves at once
// (lib/net/httpdaemon.cpp in the pinned integration). Its listener closes a
// new connection with "Too many clients" once MAX_CLIENTS workers serve one.
// A worker that has served its connection keeps its task until the scheduler
// deletes it, so the listener waits for that, instead of closing the new
// connection, and never more than MAX_CLIENTS workers of all daemons hold a
// task at once. The listeners of all daemons do not count, so a second daemon
// takes no place.
//
// The real httpdaemon.cpp runs against a socket of the test, whose Accept()
// follows a script of steps: a client connects, the workers that wait run to
// their end, or the test checks what has happened so far. When the script is
// done, Accept() throws, because the listener's loop has no other way out. A
// listener runs once, because it keeps its socket when it is left that way. A
// task of the test runs only when the test calls its Run(). A worker that has
// run is deleted only when the listener yields, and only one on every third
// yield. That is slower than Circle's scheduler on purpose, so a listener
// passes only when it yields until a place is free. Every test runs in a
// process of its own, so the daemon's counts of workers start at zero in each.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/net/httpdaemon.h>
#include <circle/net/in.h>
#include <circle/net/netsubsystem.h>
#include <circle/net/socket.h>
#include <circle/sched/scheduler.h>
#include <circle/sched/task.h>
#include <sys/types.h>
#include <sys/wait.h>

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <vector>

#include "core/testing/check.hpp"

// The two POSIX functions the test needs to run each test in a process of its
// own. They are declared here, because <unistd.h> also declares reboot(),
// differently from Circle's <circle/startup.h>, which <circle/sched/task.h>
// includes.
extern "C" pid_t fork(void);
extern "C" void _exit(int status);

namespace {

using prvsly::test::Check;

constexpr const char *kName = "httpd worker count";
constexpr u16 kServerPort = 80;        ///< The port of the daemon whose listener the test drives.
constexpr u16 kOtherPort = 8080;       ///< The port of a second daemon, which only exists.
constexpr unsigned kMaxClients = 10;   ///< `MAX_CLIENTS` in `lib/net/httpdaemon.cpp`: connections served at once.
constexpr unsigned kContentSize = 64;  ///< The content buffer of a worker, larger than `kContent`.
constexpr char kRequest[] = "GET / HTTP/1.1\r\nHost: test\r\n\r\n";  ///< What every client sends.
constexpr char kContent[] = "ok\n";    ///< What every worker answers.
constexpr u8 kClientAddress[] = {192, 0, 2, 1};  ///< The address of every client, from TEST-NET-1 (RFC 5737).
/// How many yields the test's scheduler takes to delete one finished worker: `3`. Circle's scheduler runs the
/// other ready tasks on a yield and deletes a terminated task only when its scan meets it, so a listener that
/// yields once, rather than until a place is free, fails here.
constexpr unsigned kYieldsPerDeletion = 3;
/// How often the listener may yield since the last deletion, before the test stops it as waiting for a worker
/// that never ends: `100`, far more than the `kYieldsPerDeletion` any wait for a finished worker needs.
constexpr unsigned kMaxIdleYields = 100;
/// The workers the second daemon serves when the test of the limit across daemons starts: `3`, so the first
/// daemon has `kMaxClients - kOtherWorkers` places left.
constexpr unsigned kOtherWorkers = 3;

/// @brief One step of the script that the listening socket's `Accept()` follows.
/// @return A client's socket for `Accept()` to return, or `nullptr` to go on with the next step.
using Step = std::function<CSocket *()>;

/// @brief Thrown by `Accept()` when the script is done, the only way out of the listener's loop.
struct StopListener {};

/// @brief What the test knows about a socket.
struct FakeSocket {
  bool listening = false;     ///< Whether it is a listener's socket; default `false`, a client's.
  bool request_read = false;  ///< Whether the request was handed out by `Receive()`; default `false`.
  bool served = false;        ///< Whether a worker was created for it; default `false`.
  unsigned sent = 0;          ///< The bytes sent on it; default `0`.
};

class TestDaemon;

/// @brief The state the fake socket, the test daemon and the tests share, in the process of one test.
struct World {
  std::map<const CSocket *, FakeSocket> sockets;  ///< Every socket, also once deleted; default none.
  std::deque<Step> script;                        ///< The steps `Accept()` has still to follow; default none.
  std::vector<TestDaemon *> listeners;            ///< The listeners, which live as long as the process; default none.
  std::vector<TestDaemon *> workers;              ///< The workers in the order they were created, `nullptr` once deleted; default none.
  std::size_t workers_run = 0;                    ///< How many of `workers` have run; default `0`.
  unsigned refused = 0;                           ///< Client sockets deleted without a worker; default `0`.
  unsigned live_workers = 0;                      ///< Workers that exist now; default `0`.
  unsigned most_live_workers = 0;                 ///< The most workers that existed at once; default `0`.
  unsigned yields_since_deletion = 0;             ///< Yields since a finished worker was last deleted; default `0`.
};

World g_world;

/// @brief Raw storage for an object of a Circle class whose constructor needs the whole network stack; only its member functions the test defines are called.
/// @tparam Type The class.
template <typename Type>
struct Storage {
  alignas(Type) unsigned char bytes[sizeof(Type)];  ///< The unconstructed object.

  /// @brief The object.
  /// @return A pointer to the storage as the class.
  Type *Get() { return reinterpret_cast<Type *>(bytes); }  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the class is only a name for the functions defined below
};

Storage<CNetSubSystem> g_subsystem;
Storage<CScheduler> g_scheduler;

/// @brief The webserver of the test: every path answers `kContent`, and nothing is logged.
class TestDaemon : public CHTTPDaemon {
 public:
  /// @brief A listener, with @p socket `nullptr`, or a worker for a client's socket, which counts in `g_world.live_workers`.
  /// @param socket The client's socket, or `nullptr` for a listener.
  /// @param port The port a listener listens on, `kServerPort` or `kOtherPort`.
  TestDaemon(CSocket *socket, u16 port)
      : CHTTPDaemon(g_subsystem.Get(), socket, kContentSize, port), port_(port), worker_(socket != nullptr) {
    if (worker_) {
      ++g_world.live_workers;
      g_world.most_live_workers = std::max(g_world.most_live_workers, g_world.live_workers);
    }
  }

  /// @brief Ends a daemon; a worker no longer counts in `g_world.live_workers`.
  ~TestDaemon() override {
    if (worker_) {
      --g_world.live_workers;
    }
  }

  TestDaemon(const TestDaemon &) = delete;
  TestDaemon &operator=(const TestDaemon &) = delete;

  /// @brief Creates the worker for a client's socket and records it in `g_world.workers`; it runs when the script says so.
  /// @param subsystem The network subsystem, the same as the listener's.
  /// @param socket The client's socket.
  /// @return The worker.
  CHTTPDaemon *CreateWorker(CNetSubSystem *subsystem, CSocket *socket) override {
    static_cast<void>(subsystem);
    g_world.sockets[socket].served = true;
    auto *worker = new TestDaemon(socket, port_);
    g_world.workers.push_back(worker);
    return worker;
  }

  /// @brief Answers every path with `kContent`.
  /// @param path The requested path; ignored.
  /// @param params The parameters; ignored.
  /// @param form_data The form data; ignored.
  /// @param buffer Where the content goes, `kContentSize` bytes.
  /// @param length In: the buffer's size; out: the length of `kContent` without its terminator.
  /// @param content_type Left as the daemon set it.
  /// @return `HTTPOK`.
  THTTPStatus GetContent(const char *path, const char *params, const char *form_data, u8 *buffer, unsigned *length,
                         const char **content_type) override {
    static_cast<void>(path);
    static_cast<void>(params);
    static_cast<void>(form_data);
    static_cast<void>(content_type);
    *length = sizeof kContent - 1;
    std::memcpy(buffer, kContent, *length);
    return HTTPOK;
  }

  /// @brief Logs nothing, so the test's output holds only its checks.
  /// @param remote The client's address; ignored.
  /// @param method The request's method; ignored.
  /// @param uri The request's URI; ignored.
  /// @param status The answer's status; ignored.
  /// @param length The content's length; ignored.
  void WriteAccessLog(const CIPAddress &remote, THTTPRequestMethod method, const char *uri, THTTPStatus status,
                      unsigned length) override {
    static_cast<void>(remote);
    static_cast<void>(method);
    static_cast<void>(uri);
    static_cast<void>(status);
    static_cast<void>(length);
  }

 private:
  u16 port_;     ///< The port of the daemon, which its workers inherit.
  bool worker_;  ///< Whether it was created for a client's socket.
};

/// @brief Runs every worker that has not run yet to its end, as the scheduler would; none is deleted.
void FinishWorkers() {
  while (g_world.workers_run < g_world.workers.size()) {
    g_world.workers.at(g_world.workers_run++)->Run();
  }
}

/// @brief Deletes the first worker that has run and still exists, as the scheduler deletes a terminated task.
/// @return Whether there was one to delete.
bool DeleteAFinishedWorker() {
  for (std::size_t index = 0; index < g_world.workers_run; ++index) {
    TestDaemon *&worker = g_world.workers.at(index);
    if (worker != nullptr) {
      delete worker;
      worker = nullptr;
      return true;
    }
  }
  return false;
}

}  // namespace

// The scheduler of the test: every kYieldsPerDeletion-th yield deletes one
// worker that has run, and a listener that waits for a worker that never ends
// is stopped.

CScheduler *CScheduler::Get(void) { return g_scheduler.Get(); }

void CScheduler::Yield(void) {
  if (++g_world.yields_since_deletion < kYieldsPerDeletion) {
    return;
  }
  if (DeleteAFinishedWorker()) {
    g_world.yields_since_deletion = 0;
    return;
  }
  if (g_world.yields_since_deletion > kMaxIdleYields) {
    static_cast<void>(std::fprintf(stderr, "the listener waits for a worker that never ends\n"));
    std::abort();
  }
}

// The tasks of the test run only when the test calls Run().

CTask::CTask(unsigned nStackSize, boolean bCreateSuspended) {
  static_cast<void>(nStackSize);
  static_cast<void>(bCreateSuspended);
}

CTask::~CTask(void) {}

void CTask::Run(void) {}

void CTask::SetName(const char *pName) { static_cast<void>(pName); }

CNetSocket::CNetSocket(CNetSubSystem *pNetSubSystem) : m_pNetSubSystem(pNetSubSystem) {}

CNetSocket::~CNetSocket(void) {}

int CNetSocket::Connect(const char *pHost, const char *pPort) {
  static_cast<void>(pHost);
  static_cast<void>(pPort);
  return -1;
}

// The socket of the test: a listener's socket follows the script, a client's
// socket hands out kRequest once and takes every answer.

CSocket::CSocket(CNetSubSystem *pNetSubSystem, int nProtocol) : CNetSocket(pNetSubSystem) {
  static_cast<void>(nProtocol);
  g_world.sockets[this] = FakeSocket{};
}

CSocket::~CSocket(void) {
  const FakeSocket &socket = g_world.sockets[this];
  g_world.refused += !socket.listening && !socket.served ? 1U : 0U;
}

int CSocket::Bind(u16 nOwnPort) {
  static_cast<void>(nOwnPort);
  return 0;
}

int CSocket::Listen(unsigned nBackLog) {
  static_cast<void>(nBackLog);
  g_world.sockets[this].listening = true;
  return 0;
}

CSocket *CSocket::Accept(CIPAddress *pForeignIP, u16 *pForeignPort) {
  static_cast<void>(pForeignIP);
  *pForeignPort = 0;
  while (!g_world.script.empty()) {
    const Step step = g_world.script.front();
    g_world.script.pop_front();
    if (CSocket *client = step(); client != nullptr) {
      return client;
    }
  }
  throw StopListener{};
}

int CSocket::Receive(void *pBuffer, unsigned nLength, int nFlags) {
  static_cast<void>(nFlags);
  FakeSocket &socket = g_world.sockets[this];
  if (socket.request_read || nLength < sizeof kRequest - 1) {
    return 0;
  }
  socket.request_read = true;
  std::memcpy(pBuffer, kRequest, sizeof kRequest - 1);
  return static_cast<int>(sizeof kRequest - 1);
}

int CSocket::Send(const void *pBuffer, unsigned nLength, int nFlags) {
  static_cast<void>(pBuffer);
  static_cast<void>(nFlags);
  g_world.sockets[this].sent += nLength;
  return static_cast<int>(nLength);
}

const u8 *CSocket::GetForeignIP(void) const { return kClientAddress; }

int CSocket::SetOptionReceiveTimeout(unsigned nMicroSeconds) {
  static_cast<void>(nMicroSeconds);
  return 0;
}

// What CSocket declares besides. The daemon never calls these.

int CSocket::Connect(const CIPAddress &, u16) { return -1; }

int CSocket::SendTo(const void *, unsigned, int, const CIPAddress &, u16) { return -1; }

int CSocket::ReceiveFrom(void *, unsigned, int, CIPAddress *, u16 *) { return -1; }

int CSocket::SetOptionSendTimeout(unsigned) { return -1; }

int CSocket::SetOptionBroadcast(boolean) { return -1; }

int CSocket::SetOptionAddMembership(const CIPAddress &) { return -1; }

int CSocket::SetOptionDropMembership(const CIPAddress &) { return -1; }

extern "C" void assertion_failed(const char *pExpr, const char *pFile, unsigned nLine) {
  static_cast<void>(std::fprintf(stderr, "assertion failed: %s (%s:%u)\n", pExpr, pFile, nLine));
  std::abort();
}

namespace {

/// @brief A daemon's listener, which lives as long as the process, as in Circle, where a listener never ends.
/// @param port The port it listens on.
/// @return The listener.
TestDaemon *NewListener(u16 port) {
  auto *listener = new TestDaemon(nullptr, port);
  g_world.listeners.push_back(listener);
  return listener;
}

/// @brief Lets a new listener on `kServerPort` follow a script until it is done.
/// @param steps The steps, in order.
void Serve(std::vector<Step> steps) {
  g_world.script.assign(steps.begin(), steps.end());
  try {
    NewListener(kServerPort)->Run();
  } catch (const StopListener &) {
  }
}

/// @brief The step of a client that connects.
/// @return The step.
Step Connect() {
  return [] { return new CSocket(g_subsystem.Get(), IPPROTO_TCP); };
}

/// @brief The steps of clients that connect one after another.
/// @param count How many.
/// @param steps Where the steps go.
void Connect(unsigned count, std::vector<Step> &steps) {
  for (unsigned client = 0; client < count; ++client) {
    steps.push_back(Connect());
  }
}

/// @brief The step that runs every worker that waits to its end.
/// @return The step.
Step Finish() {
  return [] {
    FinishWorkers();
    return static_cast<CSocket *>(nullptr);
  };
}

/// @brief The step that checks what has happened so far.
/// @param check The checks.
/// @return The step.
Step Expect(std::function<void()> check) {
  return [check] {
    check();
    return static_cast<CSocket *>(nullptr);
  };
}

/// @brief Counts the client sockets a worker sent an answer on.
/// @return How many client sockets got a worker and at least one byte.
unsigned Answered() {
  unsigned answered = 0;
  for (const auto &[socket, state] : g_world.sockets) {
    static_cast<void>(socket);
    answered += !state.listening && state.served && state.sent > 0 ? 1U : 0U;
  }
  return answered;
}

void TestAFinishedWorkerTakesNoPlace() {
  std::vector<Step> steps;
  Connect(kMaxClients, steps);
  steps.push_back(Finish());
  steps.push_back(Connect());
  Serve(steps);
  Check(g_world.workers.size() == kMaxClients + 1, kName,
        "a client that comes after the workers have finished gets a worker, although their tasks are not deleted yet");
  Check(g_world.refused == 0, kName, "no client is closed without an answer");
  Check(g_world.most_live_workers <= kMaxClients, kName,
        "the finished workers are deleted first, so never more than MAX_CLIENTS workers hold a task");
  FinishWorkers();
  Check(Answered() == kMaxClients + 1, kName, "and every client is answered");
}

void TestASecondDaemonDoesNotLowerTheLimit() {
  NewListener(kOtherPort);
  std::vector<Step> steps;
  Connect(kMaxClients, steps);
  Serve(steps);
  Check(g_world.workers.size() == kMaxClients, kName,
        "with a second daemon, as many clients as MAX_CLIENTS are served at once");
  Check(g_world.refused == 0, kName, "and none is closed without an answer");
}

void TestTheLimitHolds() {
  std::vector<Step> steps;
  Connect(kMaxClients + 1, steps);
  steps.push_back(Expect([] {
    Check(g_world.workers.size() == kMaxClients, kName, "a client beyond MAX_CLIENTS that are served gets no worker");
    Check(g_world.refused == 1, kName, "and is closed");
  }));
  steps.push_back(Finish());
  steps.push_back(Connect());
  Serve(steps);
  Check(g_world.workers.size() == kMaxClients + 1, kName, "the next client after the workers have finished is served");
}

void TestTheLimitCoversAllDaemons() {
  TestDaemon *other = NewListener(kOtherPort);
  for (unsigned client = 0; client < kOtherWorkers; ++client) {
    static_cast<void>(other->CreateWorker(g_subsystem.Get(), new CSocket(g_subsystem.Get(), IPPROTO_TCP)));
  }
  std::vector<Step> steps;
  Connect(kMaxClients - kOtherWorkers + 1, steps);
  steps.push_back(Expect([] {
    Check(g_world.workers.size() == kMaxClients, kName,
          "the workers the second daemon serves take places from the first daemon's clients");
    Check(g_world.refused == 1, kName, "so a client beyond MAX_CLIENTS workers of both daemons is closed");
  }));
  steps.push_back(Finish());
  steps.push_back(Connect());
  Serve(steps);
  Check(g_world.refused == 1, kName, "a client after the workers of both daemons have finished is not closed");
  Check(g_world.most_live_workers <= kMaxClients, kName,
        "never more than MAX_CLIENTS workers of both daemons hold a task");
}

/// @brief Runs a test in a process of its own and counts it as failed when the process ends any other way than with `0`.
/// @param test The test.
/// @param what What the test is about, for the line that reports a process that did not end well.
void RunAlone(void (*test)(), const char *what) {
  static_cast<void>(std::fflush(stdout));
  const pid_t child = fork();
  if (child == 0) {
    prvsly::test::Failed() = 0;  // the parent's failures so far are not this test's
    test();
    static_cast<void>(std::fflush(stdout));
    _exit(prvsly::test::Failed() == 0 ? EXIT_SUCCESS : EXIT_FAILURE);
  }
  int status = 0;
  const bool ended = child > 0 && waitpid(child, &status, 0) == child && WIFEXITED(status);
  if (!ended || WEXITSTATUS(status) != EXIT_SUCCESS) {
    ++prvsly::test::Failed();
  }
  if (!ended) {
    Check(false, kName, what);
  }
}

}  // namespace

int main() {
  RunAlone(TestAFinishedWorkerTakesNoPlace, "the test of a finished worker ran to its end");
  RunAlone(TestASecondDaemonDoesNotLowerTheLimit, "the test of a second daemon ran to its end");
  RunAlone(TestTheLimitHolds, "the test of the limit ran to its end");
  RunAlone(TestTheLimitCoversAllDaemons, "the test of the limit across daemons ran to its end");
  return prvsly::test::Finish();
}
