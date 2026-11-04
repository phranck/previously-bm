/**
 * @file responder_test.cpp
 * @brief Tests of core/mdns/responder.*: the probes and announcements on
 *        RFC 6762's schedule, answers to the group and back to a querier,
 *        a rival's claim and a router's answer, an address change, and
 *        giving up past "-99".
 *
 * The clock is the test's: each call gets the time it is made at.
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/mdns/message.hpp"
#include "core/mdns/responder.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace {

using prvsly::mdns::Address;
using prvsly::mdns::Event;
using prvsly::mdns::Milliseconds;
using prvsly::mdns::Responder;
using prvsly::mdns::Step;
using prvsly::mdns::Type;

constexpr std::string_view kHost = "next5";
constexpr Address kOwn = {10, 0, 0, 159};
constexpr Address kMoved = {10, 0, 0, 160};
constexpr Address kRouter = {10, 0, 0, 1};
constexpr Address kRivalHost = {10, 0, 0, 50};
constexpr Address kNone = {};
constexpr std::uint16_t kLegacyPort = 49152;
constexpr std::uint16_t kQueryId = 0x4242;
constexpr Milliseconds kStart{1000};

/// Checks OK for WHAT, under NAME.
void Check(bool ok, const char *name, const char *what) { prvsly::test::Check(ok, name, what); }

/// A time KMS after kStart.
constexpr Milliseconds At(long ms) { return kStart + Milliseconds{ms}; }

/// Whether STEP sends nothing and tells nothing.
bool Quiet(const Step &step) { return step.send.empty() && step.event == Event::kNone; }

/// Whether STEP sends a probe for NAME to the group.
bool Probes(const Step &step, std::string_view name) {
  const std::optional<prvsly::mdns::Question> question = prvsly::mdns::FindQuestion(step.send, name);
  return !step.to_sender && question && question->type == Type::kAny;
}

/// Whether STEP announces NAME at ADDRESS to the group, as another host reads it.
bool Announces(const Step &step, std::string_view name, const Address &address) {
  const std::optional<Address> claim =
      prvsly::mdns::FindRival(step.send, name, {.own = kRivalHost, .sender = address});
  return !step.to_sender && claim && *claim == address && step.send.size() > 2 && step.send[2] == 0x84;
}

/// A query for host.local's address, with the query ID.
std::vector<std::uint8_t> Query(std::string_view host) {
  std::vector<std::uint8_t> query = {kQueryId >> 8U, kQueryId & 0xFFU, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0};
  for (const std::string_view label : {host, std::string_view("local")}) {
    query.push_back(static_cast<std::uint8_t>(label.size()));
    query.insert(query.end(), label.begin(), label.end());
  }
  query.insert(query.end(), {0, 0, 1, 0, 1});
  return query;
}

/// Another host's announcement of NAME at ADDRESS.
std::vector<std::uint8_t> AnnouncementOf(std::string_view name, const Address &address) {
  std::array<std::uint8_t, prvsly::mdns::kWrittenMax> out{};
  const std::size_t size = prvsly::mdns::WriteAnnouncement(out, name, address);
  return {out.begin(), out.begin() + static_cast<std::ptrdiff_t>(size)};
}

/// Runs RESPONDER's three probes from kStart, for NAME.
bool ProbesThrice(Responder &responder, std::string_view name) {
  return Probes(responder.Tick(kOwn, At(0)), name) && Quiet(responder.Tick(kOwn, At(249))) &&
         Probes(responder.Tick(kOwn, At(250)), name) && Probes(responder.Tick(kOwn, At(500)), name);
}

void TestSchedule() {
  const char *name = "responder schedule";
  Responder responder(kHost);
  Check(Quiet(responder.Tick(kNone, At(0))) && !responder.Settled(), name, "without an address: nothing");
  Check(ProbesThrice(responder, kHost), name, "three probes for ANY, 250 ms apart, from the address on");
  Check(Quiet(responder.Tick(kOwn, At(749))) && !responder.Settled(), name, "not settled before 250 ms after the last");
  const Step settled = responder.Tick(kOwn, At(750));
  Check(settled.event == Event::kSettled && settled.send.empty() && responder.Settled() &&
            responder.Name().View() == kHost,
        name, "250 ms after the third probe, the name is the host's");
  Check(Announces(responder.Tick(kOwn, At(750)), kHost, kOwn) && Quiet(responder.Tick(kOwn, At(750))), name,
        "the first announcement right after");
  Check(Quiet(responder.Tick(kOwn, At(1749))) && Announces(responder.Tick(kOwn, At(1750)), kHost, kOwn), name,
        "the second one second later");
  Check(Quiet(responder.Tick(kOwn, At(60000))), name, "then no more");
}

/// A responder settled as kHost at kOwn, its announcements sent.
Responder Settled() {
  Responder responder(kHost);
  ProbesThrice(responder, kHost);
  responder.Tick(kOwn, At(750));
  responder.Tick(kOwn, At(750));
  responder.Tick(kOwn, At(1750));
  return responder;
}

void TestAnswers() {
  const char *name = "responder answers";
  Responder responder = Settled();
  const std::vector<std::uint8_t> query = Query(kHost);
  const Step multicast = responder.Receive(query, {.own = kOwn, .sender = kRivalHost}, prvsly::mdns::kPort, At(3000));
  Check(Announces(multicast, kHost, kOwn), name, "a query from port 5353: the answer goes to the group");
  Check(Quiet(responder.Receive(query, {.own = kOwn, .sender = kRivalHost}, prvsly::mdns::kPort, At(3999))), name,
        "another within a second: none");
  Check(!responder.Receive(query, {.own = kOwn, .sender = kRivalHost}, prvsly::mdns::kPort, At(4000)).send.empty(),
        name, "a second later: answered again");

  const Step legacy = responder.Receive(query, {.own = kOwn, .sender = kRivalHost}, kLegacyPort, At(4001));
  Check(legacy.to_sender && legacy.send.size() > 1 && legacy.send[0] == (kQueryId >> 8U) &&
            legacy.send[1] == (kQueryId & 0xFFU),
        name, "a query from another port: answered straight back, with its ID, at once");
  Check(Quiet(responder.Receive(Query("next4"), {.own = kOwn, .sender = kRivalHost}, prvsly::mdns::kPort, At(9000))),
        name, "a query for another name: none");

  Responder probing(kHost);
  probing.Tick(kOwn, At(0));
  Check(Quiet(probing.Receive(query, {.own = kOwn, .sender = kRivalHost}, kLegacyPort, At(10))), name,
        "while probing: no answers");
}

void TestRivals() {
  const char *name = "responder rivals";
  Responder responder(kHost);
  responder.Tick(kOwn, At(0));
  const Step router = responder.Receive(AnnouncementOf(kHost, {10, 0, 0, 135}), {.own = kOwn, .sender = kRouter},
                                        prvsly::mdns::kPort, At(100));
  Check(Quiet(router), name, "a router's answer with a stale address leaves the name");
  const Step taken = responder.Receive(AnnouncementOf(kHost, kRivalHost), {.own = kOwn, .sender = kRivalHost},
                                       prvsly::mdns::kPort, At(200));
  Check(taken.event == Event::kTaken && taken.rival == kRivalHost && responder.Name().View() == "next5-2" &&
            !responder.Settled(),
        name, "another host's claim while probing: next5-2");
  Check(Probes(responder.Tick(kOwn, At(200)), "next5-2"), name, "and probing starts over for it");

  Responder serving = Settled();
  const Step later = serving.Receive(AnnouncementOf(kHost, kRivalHost), {.own = kOwn, .sender = kRivalHost},
                                     prvsly::mdns::kPort, At(5000));
  Check(later.event == Event::kTaken && serving.Name().View() == "next5-2" && !serving.Settled(), name,
        "a claim once settled: next5-2, probed for");

  Responder crowded(kHost);
  crowded.Tick(kOwn, At(0));
  Step last;
  for (unsigned suffix = Responder::kFirstSuffix; suffix <= Responder::kSuffixMax + 1; suffix++) {
    last = crowded.Receive(AnnouncementOf(crowded.Name().View(), kRivalHost), {.own = kOwn, .sender = kRivalHost},
                           prvsly::mdns::kPort, At(suffix));
  }
  Check(last.event == Event::kGaveUp && crowded.Name().View() == "next5-99", name, "past next5-99: gives up");
  Check(Quiet(crowded.Tick(kOwn, At(9000))) &&
            Quiet(crowded.Receive(Query("next5-99"), {.own = kOwn, .sender = kRivalHost}, kLegacyPort, At(9001))),
        name, "and sends nothing more");
}

void TestMoved() {
  const char *name = "responder moved";
  Responder responder = Settled();
  const Step moved = responder.Tick(kMoved, At(7000));
  Check(moved.event == Event::kMoved && moved.send.empty(), name, "a new address is noted");
  Check(Announces(responder.Tick(kMoved, At(7000)), kHost, kMoved) && Quiet(responder.Tick(kMoved, At(7999))) &&
            Announces(responder.Tick(kMoved, At(8000)), kHost, kMoved),
        name, "and announced twice, one second apart");
  Check(Quiet(responder.Tick(kNone, At(9000))), name, "losing the address announces nothing");
}

}  // namespace

int main() {
  TestSchedule();
  TestAnswers();
  TestRivals();
  TestMoved();
  return prvsly::test::Finish();
}
