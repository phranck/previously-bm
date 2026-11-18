/**
 * @file admin_server_test.cpp
 * @brief Tests the admin's server on real sockets: the client calls of `tests/admin/client_test.py` run against it over the loopback.
 *
 * The test starts the admin on a free port, runs the Python client against it,
 * with the cases that stop and start its stand-in for the NeXT and the cases
 * about the idle and head deadlines, which it makes short (`kShortDeadlines`),
 * and passes if the client does. With `--serve [PORT]` the program serves on
 * that port, or on a free one, until it is stopped and prints its address and
 * the claim code, so the same client can be pointed at it by hand:
 *
 *   build/host/boards/desktop/admin/admin_server_test --serve 8810
 *   python3 tests/admin/client_test.py --base http://127.0.0.1:8810 --claim-code CODE
 *
 * Run from the tree's root, where the client is.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/desktop/admin/desktop_admin.hpp"
#include "boards/desktop/admin/host_platform.hpp"
#include "core/testing/check.hpp"
#include "interface/admin-crypto/scrypt.hpp"

#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <atomic>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

extern char **environ;  // NOLINT(readability-redundant-declaration): POSIX leaves it undeclared in any header

namespace {

using prvsly::test::Check;

constexpr const char *kName = "admin server";
constexpr const char *kInterpreter = "python3";
constexpr const char *kClient = "tests/admin/client_test.py";
constexpr std::string_view kServeFlag = "--serve";
/// The client's flag that hands it the claim code: `"--claim-code"`, which `tests/admin/client_test.py` reads.
constexpr std::string_view kClaimCodeFlag = "--claim-code";
constexpr const char *kConfigPath = "previous.cfg";
constexpr const char *kLogPrefix = "[admin] ";
constexpr int kUsageStatus = 2;
constexpr const char *kMissingConfig = "no/such/previous.cfg";
constexpr std::size_t kSmallDraw = 16;
/// The seconds a platform made a moment ago may have been up: far more than a test takes.
constexpr std::uint32_t kUptimeSecondsMax = 60;
/// The idle deadline of the admin the client runs against, in seconds: `0.5`, a tenth of `admin::kIdleSeconds`.
constexpr double kShortIdleSeconds = 0.5;
/// Its head deadline, in seconds: `1.5`, three times `kShortIdleSeconds`, so a connection closed at the other deadline fails the client's case.
constexpr double kShortHeadSeconds = 1.5;
/// The deadlines the client's run waits for, two seconds together instead of the fifteen of `admin::RequestDeadlines{}`.
constexpr prvsly::admin::RequestDeadlines kShortDeadlines{.idle = kShortIdleSeconds, .head = kShortHeadSeconds};
/// The client's flag that names the admin's idle deadline: `"--idle-seconds"`, which `tests/admin/client_test.py` reads.
constexpr const char *kIdleFlag = "--idle-seconds";
/// The client's flag that names the admin's head deadline: `"--header-seconds"`, which `tests/admin/client_test.py` reads.
constexpr const char *kHeaderFlag = "--header-seconds";

/** @brief Writes the log lines to the standard error. */
class StandardErrorLog final : public prvsly::admin::LogSink {
public:
  /** @brief Writes a line. @param line The line. */
  void Write(std::string_view line) override { static_cast<void>(std::fprintf(stderr, "%s%.*s\n", kLogPrefix, static_cast<int>(line.size()), line.data())); }
};

/** @brief Takes the log lines and keeps none, so a passing run prints only its checks. */
class DiscardingLog final : public prvsly::admin::LogSink {
public:
  /** @brief Drops a line. */
  void Write(std::string_view /*line*/) override {}
};

/**
 * @brief Runs the client against a base address and waits for it.
 * @param base The address, such as `http://127.0.0.1:8810`.
 * @param code The claim code the admin shows, which the client claims it with.
 * @param deadlines The admin's idle and head deadlines, which the client's cases about them wait for.
 * @return The client's exit status; `-1` if it could not be started or did not exit.
 */
int RunClient(const std::string &base, const std::string &code, prvsly::admin::RequestDeadlines deadlines) {
  std::array<std::string, 12> words{kInterpreter, kClient, "--base", base, "--slow", "--operate", std::string(kClaimCodeFlag), code,
                                    kIdleFlag, std::to_string(deadlines.idle), kHeaderFlag, std::to_string(deadlines.head)};
  std::array<char *, words.size() + 1> arguments{};
  for (std::size_t index = 0; index < words.size(); ++index) {
    arguments.at(index) = words.at(index).data();
  }
  pid_t child = 0;
  if (posix_spawnp(&child, kInterpreter, nullptr, nullptr, arguments.data(), environ) != 0) {
    return -1;
  }
  int status = 0;
  if (waitpid(child, &status, 0) != child || !WIFEXITED(status)) {
    return -1;
  }
  return WEXITSTATUS(status);
}

/**
 * @brief Serves until the program is stopped.
 * @param port The port; `0` for a free one.
 * @return The program's exit status.
 */
int Serve(std::uint16_t port) {
  StandardErrorLog log;
  prvsly::desktop::DesktopAdmin admin(kConfigPath, log);
  if (!admin.Listen(port)) {
    return EXIT_FAILURE;
  }
  const std::string_view code = admin.ClaimCode().value_or(std::string_view{});
  static_cast<void>(std::printf("http://127.0.0.1:%u %.*s %.*s\n", static_cast<unsigned>(admin.Port()), static_cast<int>(kClaimCodeFlag.size()), kClaimCodeFlag.data(),
                                static_cast<int>(code.size()), code.data()));
  static_cast<void>(std::fflush(stdout));
  const std::atomic<bool> never{false};
  admin.Run(never);
  return EXIT_SUCCESS;
}

void TestThePlatformNamesTheHostAndTheBuild() {
  prvsly::desktop::HostPlatform platform(kClient);
  Check(!platform.Hostname().empty(), kName, "the host has a name");
  Check(!platform.Version().empty(), kName, "the build has a version");
  Check(platform.ConfigPath() == kClient, kName, "the platform keeps the path it was made with");
}

void TestThePlatformSaysWhetherTheConfigurationOpens() {
  Check(prvsly::desktop::HostPlatform(kClient).ConfigReadable(), kName, "a file that exists opens");
  Check(!prvsly::desktop::HostPlatform(kMissingConfig).ConfigReadable(), kName, "a file that does not exist does not");
}

void TestThePlatformDrawsRandomBytesUpToTheLimit() {
  prvsly::desktop::HostPlatform platform(kClient);
  std::vector<std::uint8_t> small(kSmallDraw);
  std::vector<std::uint8_t> largest(prvsly::desktop::kRandomBytesMax);
  std::vector<std::uint8_t> too_many(prvsly::desktop::kRandomBytesMax + 1);
  Check(platform.FillRandom(small), kName, "a small draw works");
  Check(platform.FillRandom(largest), kName, "the largest draw works");
  Check(!platform.FillRandom(too_many), kName, "a draw above the limit is refused");
}

void TestThePlatformSaysWhatItIs() {
  prvsly::desktop::HostPlatform platform(kClient);
  const prvsly::admin::MachineFacts facts = platform.Facts();
  Check(!facts.model.empty() && !facts.commit.empty(), kName, "the simulator names itself and its build");
  Check(!facts.test_build && facts.uptime_seconds < kUptimeSecondsMax, kName, "it is no test build and has just started");
  Check(facts.boot.size() == prvsly::admin::kBootNameBytes && facts.boot.find_first_not_of("0123456789abcdef") == std::string_view::npos, kName,
        "it names its start in hexadecimal digits");
  Check(platform.Facts().boot == facts.boot && prvsly::desktop::HostPlatform(kClient).Facts().boot != facts.boot, kName,
        "the same name for as long as it runs, and another for the next start");
  for (const prvsly::admin::PowerAction action : {prvsly::admin::PowerAction::kRestart, prvsly::admin::PowerAction::kRestartAtOnce, prvsly::admin::PowerAction::kPowerOff}) {
    platform.Power(action);
  }
  Check(!platform.Facts().model.empty(), kName, "a request to restart or switch off leaves the simulator as it was");
}

void TestAPortInUseCannotBeListenedOn() {
  DiscardingLog log;
  prvsly::desktop::DesktopAdmin first(kConfigPath, log);
  prvsly::desktop::DesktopAdmin second(kConfigPath, log);
  Check(first.Listen(0), kName, "the first server listens");
  Check(!second.Listen(first.Port()), kName, "a second server on the same port does not");
}

void TestTheClientCallsRunAgainstTheServer() {
  DiscardingLog log;
  // The client signs in again and again, and the hash is `password_test`'s to test, so the admin hashes at the cheapest cost.
  prvsly::desktop::DesktopAdmin admin(kConfigPath, log, kShortDeadlines, prvsly::crypto::kScryptLeastCost);
  Check(admin.Listen(0) && admin.Port() != 0, kName, "the server listens on a free port");
  const std::string code{admin.ClaimCode().value_or(std::string_view{})};
  Check(code.size() == prvsly::admin::kClaimCodeDigits, kName, "the admin has a claim code to hand on");
  std::atomic<bool> stop{false};
  std::thread server([&admin, &stop] { admin.Run(stop); });
  const int status = RunClient("http://127.0.0.1:" + std::to_string(admin.Port()), code, kShortDeadlines);
  stop.store(true);
  server.join();
  Check(status == 0, kName, "the client calls pass over real sockets");
}

}  // namespace

int main(int argc, char **argv) {
  if (argc > 1 && std::string_view(argv[1]) == kServeFlag) {
    const unsigned long port = argc > 2 ? std::strtoul(argv[2], nullptr, 10) : 0;
    return port <= UINT16_MAX ? Serve(static_cast<std::uint16_t>(port)) : kUsageStatus;
  }
  TestThePlatformNamesTheHostAndTheBuild();
  TestThePlatformSaysWhetherTheConfigurationOpens();
  TestThePlatformDrawsRandomBytesUpToTheLimit();
  TestThePlatformSaysWhatItIs();
  TestAPortInUseCannotBeListenedOn();
  TestTheClientCallsRunAgainstTheServer();
  return prvsly::test::Finish();
}
