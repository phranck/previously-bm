/**
 * @file response_reader.cpp
 * @brief Reads an HTTP/1.1 response as it arrives: see `response_reader.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-fetch/response_reader.hpp"

#include "core/numbers/whole_number.hpp"
#include "core/text/any_case.hpp"
#include "core/text/text_bytes.hpp"
#include "core/text/trim.hpp"
#include "interface/admin-http/response_head.hpp"

#include <algorithm>
#include <array>

namespace prvsly::fetch {

namespace {

/// What ends every line of a head: `"\r\n"`.
constexpr std::string_view kLineEnd = "\r\n";

/// What ends a head: its last line's end and the blank line, `"\r\n\r\n"`.
constexpr std::string_view kHeadEnd = "\r\n\r\n";

/// The carriage return that comes before every line feed.
constexpr char kCarriageReturn = '\r';

/// The line feed that ends every line.
constexpr char kLineFeed = '\n';

/// The status line's start for the two versions this reads, each with the blank after it.
constexpr std::array<std::string_view, 2> kVersions{"HTTP/1.0 ", "HTTP/1.1 "};

/// The digits of a status: `3`.
constexpr std::size_t kStatusDigits = 3;

/// The blank between the status and its reason, and the blanks a header's value may have at its ends.
constexpr char kSpace = ' ';

/// The tab, a blank a header's value may hold.
constexpr char kTab = '\t';

/// The blanks a header's value and a chunk size may have at their ends: a space and a tab.
constexpr std::string_view kBlanks = " \t";

/// What ends a header's name: `':'`.
constexpr char kNameEnd = ':';

/// What starts a chunk's extensions: `';'`.
constexpr char kExtensionStart = ';';

/// The characters of a token besides letters and digits, as RFC 9110 names them.
constexpr std::string_view kTokenMarks = "!#$%&'*+-.^_`|~";

/// The last control character: `0x1f`.
constexpr char kLastControl = '\x1f';

/// The delete character, a control character too.
constexpr char kDelete = '\x7f';

/// The header that gives the body's length.
constexpr std::string_view kContentLengthName = "Content-Length";

/// The header that gives the body's coding.
constexpr std::string_view kTransferEncodingName = "Transfer-Encoding";

/// The one coding this reads.
constexpr std::string_view kChunkedCoding = "chunked";

/// The header that says where a redirect goes.
constexpr std::string_view kLocationName = "Location";

/// The first status of an interim response, which has no body: `100`.
constexpr int kFirstInterimStatus = 100;

/// The first status after the interim ones: `200`.
constexpr int kFirstFinalStatus = 200;

/**
 * @brief Whether a character is an ASCII digit.
 * @param character Any character.
 * @return `true` for `0` to `9`.
 */
bool IsDigit(char character) { return character >= '0' && character <= '9'; }

/**
 * @brief Whether a character is a hexadecimal digit.
 * @param character Any character.
 * @return `true` for `0` to `9`, `a` to `f` and `A` to `F`.
 */
bool IsHexDigit(char character) { return IsDigit(character) || (character >= 'a' && character <= 'f') || (character >= 'A' && character <= 'F'); }

/**
 * @brief Whether a character may stand in a header's name.
 * @param character Any character.
 * @return `true` for a letter, a digit and one of `kTokenMarks`.
 */
bool IsTokenCharacter(char character) {
  return IsDigit(character) || (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') || kTokenMarks.find(character) != std::string_view::npos;
}

/**
 * @brief Whether a line of a head holds a control character other than a tab.
 * @param line The line without its CR LF.
 * @return `true` for a line with a byte up to `kLastControl` other than `kTab`, or `kDelete`.
 */
bool HasControl(std::string_view line) {
  return std::ranges::any_of(line, [](char character) { return (character >= '\0' && character <= kLastControl && character != kTab) || character == kDelete; });
}

/**
 * @brief Reads a status line.
 * @param line The line without its CR LF.
 * @return The status from `100` to `999` for one of `kVersions`, three digits and nothing or a blank and a reason; none for anything else.
 */
std::optional<int> ReadStatusLine(std::string_view line) {
  if (!std::ranges::any_of(kVersions, [line](std::string_view version) { return line.starts_with(version); })) {
    return std::nullopt;
  }
  const std::string_view rest = line.substr(kVersions.front().size());
  if (rest.size() < kStatusDigits || (rest.size() > kStatusDigits && rest.at(kStatusDigits) != kSpace)) {
    return std::nullopt;
  }
  const std::string_view digits = rest.substr(0, kStatusDigits);
  if (!std::ranges::all_of(digits, IsDigit)) {
    return std::nullopt;
  }
  const std::optional<int> status = WholeNumber<int>(digits);
  if (!status || *status < kFirstInterimStatus) {
    return std::nullopt;
  }
  return status;
}

/**
 * @brief Reads a `Content-Length` value.
 * @param value The value without blanks at its ends.
 * @return The length for one to `kContentLengthDigitsMax` digits; none for anything else, a sign and a list too.
 */
std::optional<std::uint64_t> ReadLength(std::string_view value) {
  if (value.empty() || value.size() > kContentLengthDigitsMax || !std::ranges::all_of(value, IsDigit)) {
    return std::nullopt;
  }
  return WholeNumber<std::uint64_t>(value);
}

/**
 * @brief Whether a status has no body, whatever its head says.
 * @param status The status.
 * @return `true` for `1xx`, `http::kStatusNoContent` and `http::kStatusNotModified`.
 */
bool HasNoBody(int status) { return status < kFirstFinalStatus || status == http::kStatusNoContent || status == http::kStatusNotModified; }

}  // namespace

HeadStep ResponseReader::TakeHead(std::span<const std::uint8_t> received) {
  const std::size_t before = m_Head.size();
  const std::size_t room = kResponseHeadBytesMax - before;
  const std::string_view text = TextOfBytes(received);
  m_Head.append(text.substr(0, std::min(room, text.size())));
  // The end may have begun in the bytes of an earlier call.
  const std::size_t search_from = before < kHeadEnd.size() ? 0 : before - (kHeadEnd.size() - 1);
  const std::size_t end = m_Head.find(kHeadEnd, search_from);
  if (end == std::string::npos) {
    if (m_Head.size() >= kResponseHeadBytesMax) {
      return HeadStep{.progress = HeadProgress::kBroken, .used = 0};
    }
    return HeadStep{.progress = HeadProgress::kMore, .used = received.size()};
  }
  const std::size_t head_size = end + kHeadEnd.size();
  m_Head.resize(head_size);
  if (!ReadHead(m_Head)) {
    return HeadStep{.progress = HeadProgress::kBroken, .used = 0};
  }
  return HeadStep{.progress = HeadProgress::kWhole, .used = head_size - before};
}

bool ResponseReader::ReadHead(std::string_view head) {
  std::string_view rest = head.substr(0, head.size() - kLineEnd.size());
  bool first = true;
  bool chunked = false;
  std::optional<std::uint64_t> length{};
  int status = 0;
  bool located = false;
  while (!rest.empty()) {
    const std::size_t line_end = rest.find(kLineEnd);
    const std::string_view line = rest.substr(0, line_end);
    rest.remove_prefix(line.size() + kLineEnd.size());
    if (line.find(kCarriageReturn) != std::string_view::npos || line.find(kLineFeed) != std::string_view::npos || HasControl(line)) {
      return false;
    }
    if (first) {
      const std::optional<int> read = ReadStatusLine(line);
      if (!read) {
        return false;
      }
      status = *read;
      first = false;
      continue;
    }
    const std::size_t colon = line.find(kNameEnd);
    if (colon == std::string_view::npos || colon == 0 || !std::ranges::all_of(line.substr(0, colon), IsTokenCharacter)) {
      return false;
    }
    const std::string_view name = line.substr(0, colon);
    const std::string_view value = TrimmedText(line.substr(colon + 1), kBlanks);
    if (EqualAnyCase(name, kContentLengthName)) {
      const std::optional<std::uint64_t> read = ReadLength(value);
      if (!read || (length && *length != *read)) {
        return false;
      }
      length = read;
    } else if (EqualAnyCase(name, kTransferEncodingName)) {
      if (chunked || !EqualAnyCase(value, kChunkedCoding)) {
        return false;
      }
      chunked = true;
    } else if (EqualAnyCase(name, kLocationName) && !located) {
      m_Location = value;
      located = true;
    }
  }
  if (first || (chunked && length)) {
    return false;
  }
  m_nStatus = status;
  if (HasNoBody(status)) {
    m_Framing = Framing::kLength;
    m_bWhole = true;
  } else if (chunked) {
    m_Framing = Framing::kChunked;
  } else if (length) {
    m_Framing = Framing::kLength;
    m_nLength = *length;
    m_nRemaining = *length;
    m_bWhole = *length == 0;
  }
  return true;
}

BodyProgress ResponseReader::TakeBody(std::span<const std::uint8_t> received, BodySink &sink) {
  if (m_bWhole) {
    return BodyProgress::kWhole;
  }
  switch (m_Framing) {
    case Framing::kUntilClose:
      return received.empty() || sink.Take(received) ? BodyProgress::kMore : BodyProgress::kStopped;
    case Framing::kLength: {
      const std::size_t taken = static_cast<std::size_t>(std::min<std::uint64_t>(m_nRemaining, received.size()));
      if (taken > 0 && !sink.Take(received.first(taken))) {
        return BodyProgress::kStopped;
      }
      m_nRemaining -= taken;
      m_bWhole = m_nRemaining == 0;
      return m_bWhole ? BodyProgress::kWhole : BodyProgress::kMore;
    }
    case Framing::kChunked:
      return TakeChunked(received, sink);
  }
  return BodyProgress::kBroken;
}

BodyProgress ResponseReader::TakeChunked(std::span<const std::uint8_t> received, BodySink &sink) {
  while (!received.empty()) {
    switch (m_ChunkPart) {
      case ChunkPart::kData: {
        const std::size_t taken = static_cast<std::size_t>(std::min<std::uint64_t>(m_nRemaining, received.size()));
        if (!sink.Take(received.first(taken))) {
          return BodyProgress::kStopped;
        }
        received = received.subspan(taken);
        m_nRemaining -= taken;
        if (m_nRemaining == 0) {
          m_ChunkPart = ChunkPart::kDataEnd;
          m_nDataEndSeen = 0;
        }
        break;
      }
      case ChunkPart::kDataEnd: {
        const char expected = m_nDataEndSeen == 0 ? kCarriageReturn : kLineFeed;
        if (static_cast<char>(received.front()) != expected) {
          return BodyProgress::kBroken;
        }
        received = received.subspan(1);
        ++m_nDataEndSeen;
        if (m_nDataEndSeen == kLineEnd.size()) {
          m_ChunkPart = ChunkPart::kSizeLine;
        }
        break;
      }
      case ChunkPart::kSizeLine:
      case ChunkPart::kTrailers: {
        const char character = static_cast<char>(received.front());
        received = received.subspan(1);
        if (character != kLineFeed) {
          m_Line.push_back(character);
          const bool sizing = m_ChunkPart == ChunkPart::kSizeLine;
          // The CR before the LF counts on top of the line's own bytes.
          if (sizing && m_Line.size() > kChunkLineBytesMax + 1) {
            return BodyProgress::kBroken;
          }
          if (!sizing && ++m_nTrailerBytes > kResponseHeadBytesMax) {
            return BodyProgress::kBroken;
          }
          break;
        }
        if (m_ChunkPart == ChunkPart::kSizeLine) {
          if (!EndSizeLine()) {
            return BodyProgress::kBroken;
          }
          break;
        }
        const BodyProgress trailer = EndTrailerLine();
        if (trailer != BodyProgress::kMore) {
          return trailer;
        }
        break;
      }
    }
  }
  return BodyProgress::kMore;
}

bool ResponseReader::EndSizeLine() {
  if (!m_Line.ends_with(kCarriageReturn)) {
    return false;
  }
  std::string_view line(m_Line);
  line.remove_suffix(1);
  const std::string_view digits = TrimmedText(line.substr(0, line.find(kExtensionStart)), kBlanks);
  if (digits.empty() || digits.size() > kChunkSizeDigitsMax || !std::ranges::all_of(digits, IsHexDigit) || HasControl(line)) {
    return false;
  }
  const std::optional<std::uint64_t> size = WholeNumber<std::uint64_t>(digits, kHexadecimalBase);
  if (!size) {
    return false;
  }
  m_Line.clear();
  m_nRemaining = *size;
  m_ChunkPart = *size == 0 ? ChunkPart::kTrailers : ChunkPart::kData;
  return true;
}

BodyProgress ResponseReader::EndTrailerLine() {
  if (!m_Line.ends_with(kCarriageReturn)) {
    return BodyProgress::kBroken;
  }
  const bool blank = m_Line.size() == 1;
  m_Line.clear();
  if (blank) {
    m_bWhole = true;
    return BodyProgress::kWhole;
  }
  return BodyProgress::kMore;
}

BodyProgress ResponseReader::Closed() const {
  if (m_bWhole || (m_nStatus != 0 && m_Framing == Framing::kUntilClose)) {
    return BodyProgress::kWhole;
  }
  return BodyProgress::kBroken;
}

}  // namespace prvsly::fetch
