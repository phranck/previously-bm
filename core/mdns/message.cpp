/**
 * @file message.cpp
 * @brief Multicast DNS messages about a host's address: see `message.hpp`.
 *
 * The header's layout and the record's fields are RFC 1035 section 4.1's;
 * the top bit of a class is RFC 6762's unicast-response bit in a question
 * (section 5.4) and its cache-flush bit in a record (section 10.2).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/mdns/message.hpp"

#include "core/text/any_case.hpp"
#include "core/text/text_bytes.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::mdns {

namespace {

/// The bytes of the header: `12`, the ID, the flags, and the four
/// sections' counts, two bytes each. A message shorter than that is neither
/// a query nor a response (`IsKind`), and the first question follows it.
constexpr std::size_t kHeaderBytes = 12;
/// Where the header's flags are: byte `2`, after the ID at byte `0`.
constexpr std::size_t kFlagsOffset = 2;
constexpr std::size_t kQuestionsOffset = 4;    ///< The question count's: byte `4`.
constexpr std::size_t kAnswersOffset = 6;      ///< The answer count's: byte `6`.
constexpr std::size_t kAuthoritiesOffset = 8;  ///< The authority count's: byte `8`.
constexpr std::size_t kAdditionalsOffset = 10; ///< The additional count's: byte `10`.
/// The flags' QR bit: `0x8000`, set in a response and clear in a query.
/// `IsKind` tells the two apart by it. The announcement and the legacy
/// answer set it, and the probe, a query, doesn't.
constexpr std::uint16_t kFlagResponse = 0x8000;
/// The flags' OPCODE, bits `14` to `11`: `0x7800`. `0`, a standard query,
/// is the only one mDNS takes (RFC 6762 section 18.3), so `IsKind` takes a
/// message with any other OPCODE as neither a query nor a response.
constexpr std::uint16_t kOpcodeMask = 0x7800;
/// The flags' AA bit: `0x0400`, an authoritative answer, which every
/// response written sets.
constexpr std::uint16_t kFlagAuthoritative = 0x0400;
/// The class IN: `1`, the only class read and written.
constexpr std::uint16_t kClassIn = 1;
/// A class's top bit: `0x8000`. In a question it asks for a unicast
/// response, which the probe sets; in a record it is cache flush, which the
/// announcement sets. Reading leaves it out (`kClassMask`).
constexpr std::uint16_t kClassTopBit = 0x8000;
/// A class without its top bit: `0x7FFF`.
constexpr std::uint16_t kClassMask = 0x7FFF;
/// The bytes of a question after its name: `4`, its type and class.
constexpr std::size_t kQuestionTailBytes = 4;
/// The bytes of a record after its name: `10`, its type, class, TTL and the
/// data's length; the data follows.
constexpr std::size_t kRecordTailBytes = 10;
/// Where a record's data length is, after its name: byte `8`.
constexpr std::size_t kRecordLengthOffset = 8;
/// A label byte's top two bits: `0xC0`. `11` marks a pointer, `00` a label,
/// and `01` and `10` are reserved, which makes a name malformed.
constexpr unsigned kLabelKindMask = 0xC0;
constexpr unsigned kPointer = 0xC0;  ///< A pointer's top two bits: `0xC0`.
/// A pointer's offset bits in its first byte: `0x3F`. With the second byte
/// below them they point to an offset from `0` to `16383`.
constexpr unsigned kPointerHighMask = 0x3F;
/// The longest name: `255` bytes (RFC 1035 section 2.3.4). A longer name is
/// malformed. It also ends a name whose pointers go round: a pointer points
/// before itself, so only a label leads forward again, and each label read
/// adds to the length.
constexpr std::size_t kNameMax = 255;
/// The domain every mDNS name ends in: `"local"`, the second label read and
/// written.
constexpr std::string_view kLocal = "local";
/// Bits in a byte: `8`, the step between the bytes of the 16- and 32-bit
/// fields.
constexpr unsigned kByteBits = 8;

/** @brief Reads a received message, each field checked against its end. */
class Reader {
public:
  /**
   * @brief A reader of a message.
   * @param message The message, any bytes; it outlives the reader.
   */
  explicit Reader(std::span<const std::uint8_t> message) : m_Message(message) {}

  /**
   * @brief A byte of the message.
   * @param offset Where it is, any offset.
   * @return It; `std::nullopt` past the end.
   */
  [[nodiscard]] std::optional<std::uint8_t> Byte(std::size_t offset) const {
    if (offset >= m_Message.size()) {
      return std::nullopt;
    }
    return m_Message[offset];  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): checked above
  }

  /**
   * @brief A 16-bit field, most significant byte first.
   * @param offset Where it starts, any offset.
   * @return It, from `0` to `65535`; `std::nullopt` if it runs past the
   *         end.
   */
  [[nodiscard]] std::optional<std::uint16_t> Word(std::size_t offset) const {
    const std::optional<std::uint8_t> high = Byte(offset);
    const std::optional<std::uint8_t> low = Byte(offset + 1);
    if (!high || !low) {
      return std::nullopt;
    }
    return static_cast<std::uint16_t>((unsigned{*high} << kByteBits) | unsigned{*low});
  }

  /**
   * @brief Whether the message holds a stretch.
   * @param offset Where it starts, any offset.
   * @param length Its bytes, any number; `0` is held at any offset up to the
   *        end.
   * @return `true` if it ends within the message, `false` otherwise.
   */
  [[nodiscard]] bool Holds(std::size_t offset, std::size_t length) const {
    return offset <= m_Message.size() && length <= m_Message.size() - offset;
  }

  /**
   * @brief Reads a name, and whether it is host.local.
   *
   * Follows pointers, each to a place before itself (RFC 1035 section
   * 4.1.4: "a pointer to a prior occurance"), and counts the name's
   * length, its last zero byte included, to `kNameMax`, which also ends a
   * name that goes round.
   *
   * @param offset Where the name starts, any offset.
   * @param host The host's name, without `.local`, compared without regard
   *        to case.
   * @param next Set to where the message goes on after the name: after its
   *        zero byte, or after its first pointer.
   * @return `true` if it is `host.local`, `false` for another name;
   *         `std::nullopt` if it is malformed.
   */
  [[nodiscard]] std::optional<bool> Name(std::size_t offset, std::string_view host, std::size_t &next) const {
    const std::array<std::string_view, 2> expected = {host, kLocal};
    std::size_t position = offset;
    std::size_t length = 1;  // the zero byte that ends the name
    std::size_t label = 0;
    bool matches = true;
    bool jumped = false;
    for (;;) {
      const std::optional<std::uint8_t> head = Byte(position);
      if (!head) {
        return std::nullopt;
      }
      if ((unsigned{*head} & kLabelKindMask) == kPointer) {
        const std::optional<std::uint8_t> low = Byte(position + 1);
        const std::size_t target =
            ((std::size_t{*head} & kPointerHighMask) << kByteBits) | std::size_t{low.value_or(0)};
        if (!low || target >= position) {
          return std::nullopt;
        }
        if (!jumped) {
          next = position + 2;
          jumped = true;
        }
        position = target;
        continue;
      }
      if ((unsigned{*head} & kLabelKindMask) != 0) {
        return std::nullopt;  // the 01 and 10 kinds are reserved
      }
      if (*head == 0) {
        if (!jumped) {
          next = position + 1;
        }
        return matches && label == expected.size();
      }
      const std::size_t size = *head;
      length += size + 1;
      if (length > kNameMax || !Holds(position + 1, size)) {
        return std::nullopt;
      }
      matches = matches && label < expected.size() && LabelIs(m_Message.subspan(position + 1, size), expected.at(label));
      label++;
      position += 1 + size;
    }
  }

private:
  /**
   * @brief Whether a label is a text, as DNS compares names.
   * @param label The label's characters, `0` to `63` of them.
   * @param text The text, any.
   * @return `true` if they are the same but for case, `false` otherwise.
   */
  [[nodiscard]] static bool LabelIs(std::span<const std::uint8_t> label, std::string_view text) {
    return EqualAnyCase(TextOfBytes(label), text);
  }

  std::span<const std::uint8_t> m_Message;  ///< The message.
};

/**
 * @brief Whether a message is a standard query or response, and which.
 * @param reader The message.
 * @param response `true` for a response, `false` for a query.
 * @return `true` if its header is there, with that QR and OPCODE `0`;
 *         `false` otherwise.
 */
bool IsKind(const Reader &reader, bool response) {
  const std::optional<std::uint16_t> flags = reader.Word(kFlagsOffset);
  return reader.Holds(0, kHeaderBytes) && flags && ((*flags & kFlagResponse) != 0) == response &&
         (*flags & kOpcodeMask) == 0;
}

/** @brief How the host's A record is written. */
struct RecordKind {
  /// Its class: `kClassIn`, the default, or `kClassIn` with the cache-flush
  /// bit, `kClassTopBit`.
  std::uint16_t record_class = kClassIn;
  /// Its TTL in seconds: `kHostTtlSeconds`, the default, or
  /// `kLegacyTtlSeconds`.
  std::uint32_t ttl_seconds = kHostTtlSeconds;
};

/// The record of an announcement and a multicast answer: the cache-flush
/// bit, and 120 s, the host record's TTL.
constexpr RecordKind kAnnounced = {.record_class = kClassIn | kClassTopBit, .ttl_seconds = kHostTtlSeconds};
/// The record of a legacy unicast answer: no cache-flush bit, and 10 s.
constexpr RecordKind kLegacy = {.record_class = kClassIn, .ttl_seconds = kLegacyTtlSeconds};
/// The record a probe proposes, in its authority section: no cache-flush
/// bit, and 120 s.
constexpr RecordKind kProposed = {.record_class = kClassIn, .ttl_seconds = kHostTtlSeconds};

/** @brief Writes a message, refusing to run past its end. */
class Writer {
public:
  /**
   * @brief A writer into a buffer.
   * @param out The buffer, any size; it outlives the writer.
   */
  explicit Writer(std::span<std::uint8_t> out) : m_Out(out) {}

  /**
   * @brief Appends a byte, or notes that the buffer is full.
   * @param byte Any byte.
   */
  void Byte(std::uint8_t byte) {
    if (m_nSize >= m_Out.size()) {
      m_bFull = true;
      return;
    }
    m_Out[m_nSize++] = byte;  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): checked above
  }

  /**
   * @brief Appends a 16-bit field, most significant byte first.
   * @param word The field, any value.
   */
  void Word(std::uint16_t word) {
    Byte(static_cast<std::uint8_t>(word >> kByteBits));
    Byte(static_cast<std::uint8_t>(word));
  }

  /**
   * @brief Appends a 32-bit field, most significant byte first.
   * @param value The field, any value.
   */
  void Long(std::uint32_t value) {
    Word(static_cast<std::uint16_t>(value >> (2 * kByteBits)));
    Word(static_cast<std::uint16_t>(value));
  }

  /**
   * @brief Appends `host.local`, uncompressed.
   * @param host The host's name, `1` to `kLabelMax` characters.
   */
  void Name(std::string_view host) {
    for (const std::string_view label : {host, kLocal}) {
      Byte(static_cast<std::uint8_t>(label.size()));
      for (const char character : label) {
        Byte(static_cast<std::uint8_t>(character));
      }
    }
    Byte(0);
  }

  /**
   * @brief Appends the header.
   * @param id The ID: `0` for the announcement and the probe, the query's
   *        for a legacy answer.
   * @param flags The flags: `kFlagResponse` with `kFlagAuthoritative` for a
   *        response, `0` for the probe.
   * @param questions The questions that follow, `0` or `1`.
   * @param answers The answers that follow, `0` or `1`.
   * @param authorities The authority records that follow, `0` or `1`.
   */
  void Header(std::uint16_t id, std::uint16_t flags, std::uint16_t questions, std::uint16_t answers,
              std::uint16_t authorities) {
    Word(id);
    Word(flags);
    Word(questions);
    Word(answers);
    Word(authorities);
    Word(0);  // no additional records
  }

  /**
   * @brief Appends the host's A record.
   * @param host The host's name, `1` to `kLabelMax` characters.
   * @param kind Its class and TTL: `kAnnounced`, `kLegacy` or `kProposed`.
   * @param address The host's address, any.
   */
  void AddressRecord(std::string_view host, const RecordKind &kind, const Address &address) {
    Name(host);
    Word(static_cast<std::uint16_t>(Type::kA));
    Word(kind.record_class);
    Long(kind.ttl_seconds);
    Word(static_cast<std::uint16_t>(address.size()));
    for (const std::uint8_t byte : address) {
      Byte(byte);
    }
  }

  /**
   * @brief The message written.
   * @return Its bytes, up to the buffer's size; `0` if it didn't fit.
   */
  [[nodiscard]] std::size_t Size() const { return m_bFull ? 0 : m_nSize; }

private:
  std::span<std::uint8_t> m_Out;  ///< The buffer.
  /// The bytes written so far, from `0`, the start, to the buffer's size.
  std::size_t m_nSize = 0;
  /// `true` once something didn't fit, which makes `Size()` `0`; `false` at
  /// the start.
  bool m_bFull = false;
};

/**
 * @brief Whether a host's name can be written.
 * @param host The name, without `.local`, any.
 * @return `true` for `1` to `kLabelMax` characters, `false` otherwise.
 */
bool Writable(std::string_view host) { return !host.empty() && host.size() <= kLabelMax; }

}  // namespace

std::optional<Question> FindQuestion(std::span<const std::uint8_t> message, std::string_view host) {
  const Reader reader(message);
  if (!IsKind(reader, false)) {
    return std::nullopt;
  }
  const std::uint16_t questions = reader.Word(kQuestionsOffset).value_or(0);
  std::size_t offset = kHeaderBytes;
  for (unsigned index = 0; index < questions; index++) {
    std::size_t next = 0;
    const std::optional<bool> ours = reader.Name(offset, host, next);
    const std::optional<std::uint16_t> type = reader.Word(next);
    const std::optional<std::uint16_t> question_class = reader.Word(next + 2);
    if (!ours || !type || !question_class) {
      return std::nullopt;
    }
    const bool asks = *type == static_cast<std::uint16_t>(Type::kA) || *type == static_cast<std::uint16_t>(Type::kAny);
    if (*ours && asks && (*question_class & kClassMask) == kClassIn) {
      return Question{.id = reader.Word(0).value_or(0), .type = static_cast<Type>(*type)};
    }
    offset = next + kQuestionTailBytes;
  }
  return std::nullopt;
}

std::optional<Address> FindRival(std::span<const std::uint8_t> message, std::string_view host,
                                 const Addresses &addresses) {
  const Reader reader(message);
  if (!IsKind(reader, true)) {
    return std::nullopt;
  }
  // Questions in a response are to be ignored (RFC 6762 section 6), so
  // they are only stepped over.
  std::size_t offset = kHeaderBytes;
  const std::uint16_t questions = reader.Word(kQuestionsOffset).value_or(0);
  for (unsigned index = 0; index < questions; index++) {
    std::size_t next = 0;
    if (!reader.Name(offset, host, next) || !reader.Holds(next, kQuestionTailBytes)) {
      return std::nullopt;
    }
    offset = next + kQuestionTailBytes;
  }
  const unsigned records = unsigned{reader.Word(kAnswersOffset).value_or(0)} +
                           reader.Word(kAuthoritiesOffset).value_or(0) + reader.Word(kAdditionalsOffset).value_or(0);
  for (unsigned index = 0; index < records; index++) {
    std::size_t next = 0;
    const std::optional<bool> ours = reader.Name(offset, host, next);
    const std::optional<std::uint16_t> type = reader.Word(next);
    const std::optional<std::uint16_t> record_class = reader.Word(next + 2);
    const std::optional<std::uint16_t> length = reader.Word(next + kRecordLengthOffset);
    const std::size_t data = next + kRecordTailBytes;
    if (!ours || !type || !record_class || !length || !reader.Holds(data, *length)) {
      return std::nullopt;
    }
    if (*ours && *type == static_cast<std::uint16_t>(Type::kA) && (*record_class & kClassMask) == kClassIn &&
        *length == Address{}.size()) {
      Address address{};
      for (std::size_t byte = 0; byte < address.size(); byte++) {
        address.at(byte) = reader.Byte(data + byte).value_or(0);
      }
      if (address == addresses.sender && address != addresses.own) {
        return address;
      }
    }
    offset = data + *length;
  }
  return std::nullopt;
}

std::size_t WriteAnnouncement(std::span<std::uint8_t> out, std::string_view host, const Address &address) {
  if (!Writable(host)) {
    return 0;
  }
  Writer writer(out);
  writer.Header(0, kFlagResponse | kFlagAuthoritative, 0, 1, 0);
  writer.AddressRecord(host, kAnnounced, address);
  return writer.Size();
}

std::size_t WriteLegacyAnswer(std::span<std::uint8_t> out, std::string_view host, const Address &address,
                              const Question &question) {
  if (!Writable(host)) {
    return 0;
  }
  Writer writer(out);
  writer.Header(question.id, kFlagResponse | kFlagAuthoritative, 1, 1, 0);
  writer.Name(host);
  writer.Word(static_cast<std::uint16_t>(question.type));
  writer.Word(kClassIn);
  writer.AddressRecord(host, kLegacy, address);
  return writer.Size();
}

std::size_t WriteProbe(std::span<std::uint8_t> out, std::string_view host, const Address &address) {
  if (!Writable(host)) {
    return 0;
  }
  Writer writer(out);
  writer.Header(0, 0, 1, 0, 1);
  writer.Name(host);
  writer.Word(static_cast<std::uint16_t>(Type::kAny));
  writer.Word(kClassIn | kClassTopBit);
  writer.AddressRecord(host, kProposed, address);
  return writer.Size();
}

}  // namespace prvsly::mdns
