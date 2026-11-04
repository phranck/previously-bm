/**
 * @file message_test.cpp
 * @brief Tests of core/mdns/message.*: which questions are the host's,
 *        who claims the name, the messages written byte for byte, and
 *        malformed messages read as saying nothing.
 *
 * The messages are written out here as a querier, a router answering from
 * its DHCP leases and another host would send them.
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/mdns/message.hpp"
#include "core/testing/check.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace {

using prvsly::mdns::Address;
using prvsly::mdns::FindQuestion;
using prvsly::mdns::FindRival;
using prvsly::mdns::Question;
using prvsly::mdns::Type;

constexpr std::string_view kHost = "next5";
constexpr Address kOwn = {10, 0, 0, 159};
constexpr Address kStale = {10, 0, 0, 135};
constexpr Address kRouter = {10, 0, 0, 1};
constexpr Address kRivalHost = {10, 0, 0, 50};
constexpr std::uint16_t kQueryId = 0x1234;
constexpr std::uint16_t kTypeAaaa = 28;
constexpr std::uint16_t kTypeText = 16;
constexpr std::uint16_t kClassIn = 1;
constexpr std::uint16_t kClassChaos = 3;
constexpr std::uint16_t kTopBit = 0x8000;
constexpr std::uint16_t kResponseFlags = 0x8400;
constexpr std::uint16_t kOpcodeStatus = 0x1000;
constexpr std::uint8_t kPointer = 0xC0;
constexpr std::uint8_t kReservedLabel = 0x40;
constexpr std::size_t kHeaderBytes = 12;
constexpr std::size_t kLongLabel = 63;

/// Checks OK for WHAT, under NAME.
void Check(bool ok, const char *name, const char *what) { prvsly::test::Check(ok, name, what); }

/** @brief A message, put together field by field. */
class Message {
public:
  /**
   * @brief A message's header.
   * @param id Its ID.
   * @param flags Its flags.
   * @param counts Its questions, answers, authorities and additionals.
   */
  Message(std::uint16_t id, std::uint16_t flags, std::initializer_list<std::uint16_t> counts) {
    Word(id);
    Word(flags);
    for (const std::uint16_t count : counts) {
      Word(count);
    }
  }

  /** @brief Appends a byte. @param byte The byte. @return This message. */
  Message &Byte(std::uint8_t byte) {
    m_Bytes.push_back(byte);
    return *this;
  }

  /** @brief Appends a 16-bit field. @param word The field. @return This message. */
  Message &Word(std::uint16_t word) {
    return Byte(static_cast<std::uint8_t>(word >> 8U)).Byte(static_cast<std::uint8_t>(word));
  }

  /**
   * @brief Appends labels, without ending the name.
   * @param labels The labels.
   * @return This message.
   */
  Message &Labels(std::initializer_list<std::string_view> labels) {
    for (const std::string_view label : labels) {
      Byte(static_cast<std::uint8_t>(label.size()));
      for (const char character : label) {
        Byte(static_cast<std::uint8_t>(character));
      }
    }
    return *this;
  }

  /** @brief Appends a name and its zero byte. @param labels Its labels. @return This message. */
  Message &Name(std::initializer_list<std::string_view> labels) { return Labels(labels).Byte(0); }

  /** @brief Appends a pointer. @param offset Where it points. @return This message. */
  Message &Pointer(std::uint16_t offset) {
    return Byte(static_cast<std::uint8_t>(kPointer | (offset >> 8U))).Byte(static_cast<std::uint8_t>(offset));
  }

  /** @brief Appends a question's type and class. @param type Its type. @param question_class Its class. @return This message. */
  Message &Asks(std::uint16_t type, std::uint16_t question_class) { return Word(type).Word(question_class); }

  /**
   * @brief Appends a record's fields after its name.
   * @param type Its type.
   * @param record_class Its class.
   * @param data Its data.
   * @return This message.
   */
  Message &Record(std::uint16_t type, std::uint16_t record_class, std::span<const std::uint8_t> data) {
    Word(type).Word(record_class).Word(0).Word(prvsly::mdns::kHostTtlSeconds);
    Word(static_cast<std::uint16_t>(data.size()));
    for (const std::uint8_t byte : data) {
      Byte(byte);
    }
    return *this;
  }

  /** @brief Appends an A record's fields. @param address Its address. @return This message. */
  Message &A(const Address &address) { return Record(1, kClassIn | kTopBit, address); }

  /** @brief Where the next byte goes. @return Its offset. */
  [[nodiscard]] std::uint16_t Here() const { return static_cast<std::uint16_t>(m_Bytes.size()); }

  /** @brief The bytes. @return The message. */
  [[nodiscard]] std::span<const std::uint8_t> Bytes() const { return m_Bytes; }

private:
  std::vector<std::uint8_t> m_Bytes;  ///< The bytes so far.
};

/// A query with one question for NAME, of TYPE and CLASS.
Message Query(std::initializer_list<std::string_view> name, std::uint16_t type, std::uint16_t question_class) {
  Message query(kQueryId, 0, {1, 0, 0, 0});
  query.Name(name).Asks(type, question_class);
  return query;
}

/// Whether FindQuestion() finds a question in MESSAGE for kHost.
bool Finds(const Message &message) { return FindQuestion(message.Bytes(), kHost).has_value(); }

void TestQuestions() {
  const char *name = "mdns questions";
  const std::optional<Question> legacy = FindQuestion(Query({"next5", "local"}, 1, kClassIn).Bytes(), kHost);
  Check(legacy && legacy->id == kQueryId && legacy->type == Type::kA, name, "next5.local A: found, with its ID");
  Check(Finds(Query({"NEXT5", "Local"}, 1, kClassIn)), name, "names compare without regard to case");
  const std::optional<Question> any = FindQuestion(Query({"next5", "local"}, 255, kClassIn | kTopBit).Bytes(), kHost);
  Check(any && any->type == Type::kAny, name, "ANY with the unicast-response bit: found");

  // macOS asks for several names at once and compresses the later ones.
  Message several(0, 0, {2, 0, 0, 0});
  several.Labels({"other"});
  const std::uint16_t local = several.Here();
  several.Name({"local"}).Asks(1, kClassIn);
  several.Labels({"next5"}).Pointer(local).Asks(1, kClassIn);
  Check(Finds(several), name, "a second question, its \"local\" compressed: found");

  Check(!Finds(Query({"next4", "local"}, 1, kClassIn)) && !Finds(Query({"next5", "lan"}, 1, kClassIn)) &&
            !Finds(Query({"next5"}, 1, kClassIn)) && !Finds(Query({"next5", "local", "example"}, 1, kClassIn)) &&
            !Finds(Query({"next", "local"}, 1, kClassIn)),
        name, "other names: not found");
  Check(!Finds(Query({"next5", "local"}, kTypeAaaa, kClassIn)) && !Finds(Query({"next5", "local"}, 1, kClassChaos)),
        name, "AAAA, and class CH: not found");

  Message response(0, kResponseFlags, {1, 0, 0, 0});
  response.Name({"next5", "local"}).Asks(1, kClassIn);
  Message status(0, kOpcodeStatus, {1, 0, 0, 0});
  status.Name({"next5", "local"}).Asks(1, kClassIn);
  Check(!Finds(response) && !Finds(status), name, "a response, and an OPCODE other than 0: not found");
}

void TestMalformedQuestions() {
  const char *name = "mdns malformed";
  const Message whole = Query({"next5", "local"}, 1, kClassIn);
  const std::span<const std::uint8_t> bytes = whole.Bytes();
  Check(!FindQuestion(bytes.first(kHeaderBytes - 1), kHost) && !FindQuestion(bytes.first(bytes.size() - 1), kHost),
        name, "a header or a question cut short");

  // The question's name points ahead, past the question, to bytes that
  // spell the host's name.
  Message forward(0, 0, {1, 0, 0, 0});
  forward.Pointer(static_cast<std::uint16_t>(kHeaderBytes + 2 + 4)).Asks(1, kClassIn);
  forward.Name({"next5", "local"});
  Message itself(0, 0, {1, 0, 0, 0});
  itself.Pointer(static_cast<std::uint16_t>(kHeaderBytes)).Asks(1, kClassIn);
  Check(!Finds(forward) && !Finds(itself), name, "a pointer ahead, or to itself");

  // Each pointer points back, into a label the name then reads again, and
  // round it goes.
  Message loop(0, 0, {1, 0, 0, 0});
  loop.Labels({"next5"});
  const std::uint16_t back = loop.Here();
  loop.Labels({"x"}).Pointer(back);
  Check(!Finds(loop), name, "pointers that go round");

  Message reserved(0, 0, {1, 0, 0, 0});
  reserved.Byte(kReservedLabel).Byte(0).Asks(1, kClassIn);
  Check(!Finds(reserved), name, "a reserved kind of label");

  const std::string_view long_label(
      "abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijk", kLongLabel);
  Message too_long(0, 0, {2, 0, 0, 0});
  too_long.Name({long_label, long_label, long_label, long_label, "local"}).Asks(1, kClassIn);
  too_long.Name({"next5", "local"}).Asks(1, kClassIn);
  Check(!Finds(too_long), name, "a name over 255 bytes ends the reading");

  Message missing(0, 0, {2, 0, 0, 0});
  missing.Name({"other", "local"}).Asks(1, kClassIn);
  Check(!Finds(missing), name, "fewer questions than the header counts");
}

/// What FindRival() finds in MESSAGE for kHost, kOwn being its address and
/// SENDER the response's sender.
std::optional<Address> Rival(const Message &message, const Address &sender) {
  return FindRival(message.Bytes(), kHost, {.own = kOwn, .sender = sender});
}

void TestRivals() {
  const char *name = "mdns rivals";
  // A router answering from its DHCP leases: the address of the Raspberry
  // Pi OS days beside the current one, the second name compressed; and,
  // alone, as it gives it beside another answer.
  Message router(0, kResponseFlags, {0, 2, 0, 0});
  const std::uint16_t first = router.Here();
  router.Name({"next5", "local"}).A(kStale);
  router.Pointer(first).A(kOwn);
  Message stale(0, kResponseFlags, {0, 1, 0, 0});
  stale.Name({"next5", "local"}).A(kStale);
  Check(!Rival(router, kRouter) && !Rival(stale, kRouter), name,
        "a router's answer for the name, with a stale address beside the own one or alone: no rival");

  Message rival(0, kResponseFlags, {0, 1, 0, 0});
  rival.Name({"NEXT5", "local"}).A(kRivalHost);
  const std::optional<Address> found = Rival(rival, kRivalHost);
  Check(found && *found == kRivalHost, name, "a host that claims the name for itself is a rival");
  Check(!Rival(rival, kRouter), name, "the same answer from another sender is a proxy's: no rival");

  Message own(0, kResponseFlags, {0, 1, 0, 0});
  own.Name({"next5", "local"}).A(kOwn);
  Check(!Rival(own, kOwn), name, "the host's own answer: no rival");

  Message elsewhere(0, kResponseFlags, {1, 0, 1, 1});
  elsewhere.Name({"next5", "local"}).Asks(1, kClassIn);  // a question, to be stepped over
  elsewhere.Name({"next4", "local"}).A(kRivalHost);
  elsewhere.Name({"next5", "local"}).A(kRivalHost);
  Check(Rival(elsewhere, kRivalHost).has_value(), name,
        "a question stepped over, another name left, an additional record read");

  const std::array<std::uint8_t, 16> six{};
  Message other_types(0, kResponseFlags, {0, 2, 0, 0});
  other_types.Name({"next5", "local"}).Record(kTypeAaaa, kClassIn, six);
  other_types.Name({"next5", "local"}).Record(1, kClassIn, six);
  Check(!Rival(other_types, Address{}), name, "AAAA, and an A record of 16 bytes: no rival");
  // A TXT record whose four bytes happen to be the sender's address.
  Message text(0, kResponseFlags, {0, 1, 0, 0});
  text.Name({"next5", "local"}).Record(kTypeText, kClassIn, kRivalHost);
  Check(!Rival(text, kRivalHost), name, "a record of another type, four bytes long: no rival");

  Message query(kQueryId, 0, {0, 1, 0, 0});
  query.Name({"next5", "local"}).A(kRivalHost);
  Message cut(0, kResponseFlags, {0, 1, 0, 0});
  cut.Name({"next5", "local"}).A(kRivalHost);
  Check(!Rival(query, kRivalHost) &&
            !FindRival(cut.Bytes().first(cut.Bytes().size() - 1), kHost, {.own = kOwn, .sender = kRivalHost}),
        name, "a query, and a record cut short: no rival");
}

/// The bytes of host.local, uncompressed.
std::vector<std::uint8_t> NameBytes() { return {5, 'n', 'e', 'x', 't', '5', 5, 'l', 'o', 'c', 'a', 'l', 0}; }

/// Appends BYTES to INTO.
void Append(std::vector<std::uint8_t> &into, std::initializer_list<std::uint8_t> bytes) {
  into.insert(into.end(), bytes);
}

void TestWritten() {
  const char *name = "mdns written";
  std::array<std::uint8_t, prvsly::mdns::kWrittenMax> out{};

  const std::size_t announced = prvsly::mdns::WriteAnnouncement(out, kHost, kOwn);
  std::vector<std::uint8_t> announcement = {0, 0, 0x84, 0, 0, 0, 0, 1, 0, 0, 0, 0};
  const std::vector<std::uint8_t> host = NameBytes();
  announcement.insert(announcement.end(), host.begin(), host.end());
  Append(announcement, {0, 1, 0x80, 1, 0, 0, 0, 120, 0, 4, 10, 0, 0, 159});
  Check(announced == announcement.size() && std::equal(announcement.begin(), announcement.end(), out.begin()),
        name, "the announcement, byte for byte: ID 0, QR and AA, the A record with cache flush and 120 s");

  const std::size_t answered =
      prvsly::mdns::WriteLegacyAnswer(out, kHost, kOwn, Question{.id = kQueryId, .type = Type::kAny});
  std::vector<std::uint8_t> legacy = {0x12, 0x34, 0x84, 0, 0, 1, 0, 1, 0, 0, 0, 0};
  legacy.insert(legacy.end(), host.begin(), host.end());
  Append(legacy, {0, 255, 0, 1});
  legacy.insert(legacy.end(), host.begin(), host.end());
  Append(legacy, {0, 1, 0, 1, 0, 0, 0, 10, 0, 4, 10, 0, 0, 159});
  Check(answered == legacy.size() && std::equal(legacy.begin(), legacy.end(), out.begin()), name,
        "the legacy answer: the query's ID and question, no cache flush, 10 s");
  const std::span<const std::uint8_t> written = std::span<const std::uint8_t>(out).first(answered);
  const std::optional<Address> to_another = FindRival(written, kHost, {.own = kRivalHost, .sender = kOwn});
  Check(!FindRival(written, kHost, {.own = kOwn, .sender = kOwn}) && to_another && *to_another == kOwn, name,
        "the legacy answer: no rival to the host, a first-hand claim to another");

  const std::size_t probed = prvsly::mdns::WriteProbe(out, kHost, kOwn);
  const std::optional<Question> probe = FindQuestion(std::span<const std::uint8_t>(out).first(probed), kHost);
  // The question's class follows the header, the name and the type.
  const std::size_t probe_class = kHeaderBytes + host.size() + 2;
  Check(probe && probe->type == Type::kAny && out.at(probe_class) == 0x80 && out.at(probed - 1) == 159 &&
            out.at(9) == 1,
        name, "the probe: a question for ANY asking for unicast, the proposed record as authority");

  const std::string_view sixty_four("abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijkl", 64);
  std::array<std::uint8_t, kHeaderBytes> small{};
  Check(prvsly::mdns::WriteAnnouncement(out, "", kOwn) == 0 && prvsly::mdns::WriteProbe(out, sixty_four, kOwn) == 0 &&
            prvsly::mdns::WriteAnnouncement(small, kHost, kOwn) == 0,
        name, "no name, a label of 64, or too little room: nothing written");
}

}  // namespace

int main() {
  TestQuestions();
  TestMalformedQuestions();
  TestRivals();
  TestWritten();
  return prvsly::test::Finish();
}
