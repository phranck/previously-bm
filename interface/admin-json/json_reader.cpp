/**
 * @file json_reader.cpp
 * @brief The strict JSON reader: see `json_reader.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-json/json_reader.hpp"

#include "core/memory/span_at.hpp"
#include "core/numbers/whole_number.hpp"
#include "core/text/utf8.hpp"

#include <algorithm>

namespace prvsly::json {

namespace {

constexpr char kQuote = '"';                       ///< Starts and ends a string.
constexpr char kBackslash = '\\';                  ///< Starts an escape in a string.
constexpr char kObjectOpen = '{';                  ///< Opens an object.
constexpr char kObjectClose = '}';                 ///< Closes an object.
constexpr char kArrayOpen = '[';                   ///< Opens an array.
constexpr char kArrayClose = ']';                  ///< Closes an array.
constexpr char kComma = ',';                       ///< Between two elements or members.
constexpr char kColon = ':';                       ///< Between a key and its value.
constexpr char kMinus = '-';                       ///< Before a negative number.
constexpr char kPlus = '+';                        ///< Before an exponent's digits, if it has one.
constexpr std::string_view kBlanks = " \t\r\n";    ///< What may stand between tokens.
constexpr std::string_view kTrue = "true";         ///< The word for `Kind::kTrue`.
constexpr std::string_view kFalse = "false";       ///< The word for `Kind::kFalse`.
constexpr std::string_view kNull = "null";         ///< The word for `Kind::kNull`.
constexpr std::string_view kNotWhole = ".eE";      ///< Characters that make a number no whole number.
constexpr char kLastControl = '\x1f';              ///< The last character a string may not hold unescaped.
constexpr std::size_t kUnicodeDigits = 4;          ///< The hex digits after `\u`.
constexpr std::size_t kEscapeLength = 2;           ///< A backslash and the character after it.
constexpr char32_t kHighSurrogateFirst = 0xD800;   ///< The first high surrogate.
constexpr char32_t kLowSurrogateFirst = 0xDC00;    ///< The first low surrogate.
constexpr char32_t kLowSurrogateLast = 0xDFFF;     ///< The last low surrogate.
constexpr char32_t kSurrogateRange = 0x400;        ///< How many surrogates each half has.
constexpr char32_t kSupplementaryFirst = 0x10000;  ///< The first code point a pair writes.

/** @brief A string's text after its escapes: what it needs, and whether it is right. */
struct Decoded {
  bool valid = false;        ///< `true` if every escape, surrogate and byte is right; `false` by default.
  std::size_t length = 0;    ///< The bytes the text takes, written or not; `0` by default.
};

/** @brief Writes a decoded string's bytes into a buffer that may be too small, counting all. */
class Sink {
public:
  /**
   * @brief A sink into a buffer.
   * @param out The buffer, any size, even empty.
   */
  explicit Sink(std::span<char> out) : m_Out(out) {}

  /**
   * @brief Takes one byte.
   * @param byte Any byte.
   */
  void Put(char byte) {
    if (m_nLength < m_Out.size()) {
      At(m_Out, m_nLength) = byte;
    }
    ++m_nLength;
  }

  /**
   * @brief Takes a code point as UTF-8.
   * @param code_point A code point `EncodeUtf8()` can write.
   */
  void PutCodePoint(char32_t code_point) {
    std::array<char, kUtf8BytesMax> bytes{};
    const std::size_t count = EncodeUtf8(code_point, bytes);
    for (std::size_t index = 0; index < count; ++index) {
      Put(At(std::span<const char>{bytes}, index));
    }
  }

  /**
   * @brief The bytes taken.
   * @return The count, written or not.
   */
  [[nodiscard]] std::size_t Length() const { return m_nLength; }

private:
  std::span<char> m_Out;       ///< The buffer.
  std::size_t m_nLength = 0;   ///< The bytes taken so far; `0` at the start.
};

/**
 * @brief The code unit `\uXXXX` names.
 * @param text The text from the `u`'s backslash on.
 * @return The code unit; `std::nullopt` unless four hex digits follow `\u`.
 */
std::optional<char32_t> CodeUnit(std::string_view text) {
  if (!text.starts_with("\\u") || text.size() < kEscapeLength + kUnicodeDigits) {
    return std::nullopt;
  }
  const std::optional<unsigned> unit = WholeNumber<unsigned>(text.substr(kEscapeLength, kUnicodeDigits), kHexadecimalBase);
  return unit ? std::optional<char32_t>{*unit} : std::nullopt;
}

/**
 * @brief What an escape after a backslash stands for.
 * @param character The character after the backslash.
 * @return The character it stands for; `std::nullopt` for a character that
 *         names no single-character escape.
 */
std::optional<char> SimpleEscape(char character) {
  switch (character) {
    case kQuote:
    case kBackslash:
    case '/':
      return character;
    case 'b':
      return '\b';
    case 'f':
      return '\f';
    case 'n':
      return '\n';
    case 'r':
      return '\r';
    case 't':
      return '\t';
    default:
      return std::nullopt;
  }
}

/**
 * @brief Resolves a string's escapes and checks its bytes.
 * @param raw What stands between a string's quotes.
 * @param out Where the text goes; an empty span only checks.
 * @return Whether the string is right, and the bytes its text takes.
 */
Decoded Decode(std::string_view raw, std::span<char> out) {
  Sink sink(out);
  std::size_t position = 0;
  while (position < raw.size()) {
    const std::string_view rest = raw.substr(position);
    const char first = At(std::span<const char>{rest}, 0);
    if (static_cast<unsigned char>(first) <= static_cast<unsigned char>(kLastControl)) {
      return {};
    }
    if (first != kBackslash) {
      const Utf8Step step = NextCodePoint(rest);
      if (IsMalformed(step)) {
        return {};
      }
      for (std::size_t index = 0; index < step.bytes; ++index) {
        sink.Put(At(std::span<const char>{rest}, index));
      }
      position += step.bytes;
      continue;
    }
    if (rest.size() < kEscapeLength) {
      return {};
    }
    const char named = At(std::span<const char>{rest}, 1);
    if (const std::optional<char> simple = SimpleEscape(named)) {
      sink.Put(*simple);
      position += kEscapeLength;
      continue;
    }
    const std::optional<char32_t> unit = CodeUnit(rest);
    if (!unit) {
      return {};
    }
    position += kEscapeLength + kUnicodeDigits;
    if (*unit < kHighSurrogateFirst || *unit > kLowSurrogateLast) {
      sink.PutCodePoint(*unit);
      continue;
    }
    const std::optional<char32_t> low = *unit < kLowSurrogateFirst ? CodeUnit(raw.substr(position)) : std::nullopt;
    if (!low || *low < kLowSurrogateFirst || *low > kLowSurrogateLast) {
      return {};
    }
    position += kEscapeLength + kUnicodeDigits;
    sink.PutCodePoint(kSupplementaryFirst + (*unit - kHighSurrogateFirst) * kSurrogateRange + (*low - kLowSurrogateFirst));
  }
  return {.valid = true, .length = sink.Length()};
}

/** @brief Reads a body into a table of nodes. */
class Parser {
public:
  /**
   * @brief A parser of a body.
   * @param text The body, any bytes; it outlives the parser.
   * @param nodes Where the values go: the document's table, which bounds
   *        how many a body may hold.
   * @param string_bytes_max The most bytes of a string value between its
   *        quotes, as `DocumentBase::Parse()` takes it.
   */
  Parser(std::string_view text, std::span<Node> nodes, std::size_t string_bytes_max)
      : m_Text(text), m_Nodes(nodes), m_nStringBytesMax(string_bytes_max) {}

  /**
   * @brief Reads the whole body as one value.
   * @return `true` if the body is one value and nothing else, within the
   *         limits.
   */
  bool Run() {
    if (!ReadValue(0)) {
      return false;
    }
    SkipBlanks();
    return m_nPosition == m_Text.size();
  }

private:
  /**
   * @brief Skips what may stand between tokens.
   */
  void SkipBlanks() {
    const std::size_t next = m_Text.find_first_not_of(kBlanks, m_nPosition);
    m_nPosition = next == std::string_view::npos ? m_Text.size() : next;
  }

  /**
   * @brief Whether the next character is one, and takes it if so.
   * @param character The character looked for.
   * @return `true` if it was there and is taken.
   */
  bool Take(char character) {
    if (m_nPosition < m_Text.size() && At(std::span<const char>{m_Text}, m_nPosition) == character) {
      ++m_nPosition;
      return true;
    }
    return false;
  }

  /**
   * @brief The character at a place, or none past the end.
   * @param offset How far past the position.
   * @return The character, or `'\0'` past the end.
   */
  [[nodiscard]] char Peek(std::size_t offset = 0) const {
    return m_nPosition + offset < m_Text.size() ? At(std::span<const char>{m_Text}, m_nPosition + offset) : '\0';
  }

  /**
   * @brief Adds a node.
   * @param kind What the value is.
   * @param begin Where its text starts.
   * @param length Its text's bytes.
   * @return Its place, or `std::nullopt` if the table is full.
   */
  std::optional<std::size_t> Add(Kind kind, std::size_t begin, std::size_t length) {
    if (m_nCount == m_Nodes.size()) {
      return std::nullopt;
    }
    At(m_Nodes, m_nCount) = {.kind = kind, .begin = begin, .length = length, .count = 1};
    return m_nCount++;
  }

  /**
   * @brief Reads a value.
   * @param depth How many arrays and objects it is inside.
   * @return `true` if a value was read.
   */
  bool ReadValue(std::size_t depth) {
    SkipBlanks();
    switch (Peek()) {
      case kObjectOpen:
        return ReadObject(depth);
      case kArrayOpen:
        return ReadArray(depth);
      case kQuote:
        return ReadString(m_nStringBytesMax, Kind::kString).has_value();
      case 't':
        return ReadWord(kTrue, Kind::kTrue);
      case 'f':
        return ReadWord(kFalse, Kind::kFalse);
      case 'n':
        return ReadWord(kNull, Kind::kNull);
      default:
        return ReadNumber();
    }
  }

  /**
   * @brief Reads one of the words `true`, `false` and `null`.
   * @param word The word.
   * @param kind The kind it names.
   * @return `true` if the text is at the word.
   */
  bool ReadWord(std::string_view word, Kind kind) {
    if (!std::string_view(m_Text).substr(m_nPosition).starts_with(word)) {
      return false;
    }
    m_nPosition += word.size();
    return Add(kind, 0, 0).has_value();
  }

  /**
   * @brief Counts digits from the position on, and takes them.
   * @return How many there were.
   */
  std::size_t TakeDigits() {
    std::size_t digits = 0;
    while (Peek() >= '0' && Peek() <= '9') {
      ++m_nPosition;
      ++digits;
    }
    return digits;
  }

  /**
   * @brief Reads a number as the JSON grammar has it.
   * @return `true` if one is at the position.
   */
  bool ReadNumber() {
    const std::size_t begin = m_nPosition;
    Take(kMinus);
    if (Peek() == '0') {
      ++m_nPosition;
    } else if (Peek() < '1' || Peek() > '9' || TakeDigits() == 0) {
      return false;
    }
    if (Take('.') && TakeDigits() == 0) {
      return false;
    }
    if (Take('e') || Take('E')) {
      if (!Take(kPlus)) {
        Take(kMinus);
      }
      if (TakeDigits() == 0) {
        return false;
      }
    }
    return Add(Kind::kNumber, begin, m_nPosition - begin).has_value();
  }

  /**
   * @brief Reads a string and checks it.
   * @param limit The most bytes between its quotes.
   * @param kind The kind the node gets: `Kind::kString` for a key as well.
   * @return The node's place, or `std::nullopt` for a string that is open,
   *         too long, wrong, or one too many for the table.
   */
  std::optional<std::size_t> ReadString(std::size_t limit, Kind kind) {
    if (!Take(kQuote)) {
      return std::nullopt;
    }
    const std::size_t begin = m_nPosition;
    while (m_nPosition < m_Text.size() && Peek() != kQuote) {
      m_nPosition += Peek() == kBackslash ? kEscapeLength : 1;
    }
    if (m_nPosition >= m_Text.size()) {
      return std::nullopt;
    }
    const std::size_t length = m_nPosition - begin;
    ++m_nPosition;
    if (length > limit || !Decode(m_Text.substr(begin, length), {}).valid) {
      return std::nullopt;
    }
    return Add(kind, begin, length);
  }

  /**
   * @brief Whether a key was used before in an object.
   * @param object The object's place.
   * @param key The key's place, the last node so far.
   * @return `true` if an earlier key reads the same.
   */
  [[nodiscard]] bool KeyRepeats(std::size_t object, std::size_t key) const {  // NOLINT(bugprone-easily-swappable-parameters): two places in the node table
    std::array<char, kKeyBytesMax> mine{};
    std::array<char, kKeyBytesMax> other{};
    const Decoded decoded = DecodeNode(key, mine);
    for (std::size_t earlier = object + 1; earlier < key; earlier += 1 + At(m_Nodes, earlier + 1).count) {
      const Decoded theirs = DecodeNode(earlier, other);
      if (std::string_view(mine.data(), decoded.length) == std::string_view(other.data(), theirs.length)) {
        return true;
      }
    }
    return false;
  }

  /**
   * @brief Decodes a string node's text.
   * @param index The node's place.
   * @param out Where the text goes.
   * @return The decoding.
   */
  [[nodiscard]] Decoded DecodeNode(std::size_t index, std::span<char> out) const {
    const Node &node = At(m_Nodes, index);
    return Decode(m_Text.substr(node.begin, node.length), out);
  }

  /**
   * @brief Reads an object.
   * @param depth How many arrays and objects it is inside.
   * @return `true` if one was read.
   */
  bool ReadObject(std::size_t depth) {
    Take(kObjectOpen);
    const std::optional<std::size_t> object = depth < kDepthMax ? Add(Kind::kObject, 0, 0) : std::nullopt;
    if (!object) {
      return false;
    }
    SkipBlanks();
    if (!Take(kObjectClose)) {
      for (bool another = true; another; another = Take(kComma)) {
        SkipBlanks();
        const std::optional<std::size_t> key = ReadString(kKeyBytesMax, Kind::kString);
        SkipBlanks();
        if (!key || KeyRepeats(*object, *key) || !Take(kColon) || !ReadValue(depth + 1)) {
          return false;
        }
        SkipBlanks();
      }
      if (!Take(kObjectClose)) {
        return false;
      }
    }
    At(m_Nodes, *object).count = m_nCount - *object;
    return true;
  }

  /**
   * @brief Reads an array.
   * @param depth How many arrays and objects it is inside.
   * @return `true` if one was read.
   */
  bool ReadArray(std::size_t depth) {
    Take(kArrayOpen);
    const std::optional<std::size_t> array = depth < kDepthMax ? Add(Kind::kArray, 0, 0) : std::nullopt;
    if (!array) {
      return false;
    }
    SkipBlanks();
    if (!Take(kArrayClose)) {
      for (bool another = true; another; another = Take(kComma)) {
        if (!ReadValue(depth + 1)) {
          return false;
        }
        SkipBlanks();
      }
      if (!Take(kArrayClose)) {
        return false;
      }
    }
    At(m_Nodes, *array).count = m_nCount - *array;
    return true;
  }

  std::string_view m_Text;                ///< The body.
  std::span<Node> m_Nodes;                ///< The table the values go into.
  std::size_t m_nPosition = 0;            ///< The next character to read; `0` at the start.
  std::size_t m_nCount = 0;               ///< The nodes added so far; `0` at the start.
  std::size_t m_nStringBytesMax = kStringBytesMax;  ///< The most bytes of a string value; `kStringBytesMax` unless the constructor says otherwise.
};

}  // namespace

bool DocumentBase::Parse(std::string_view text, std::size_t string_bytes_max) {
  m_Text = {};
  m_Nodes.front() = Node{};
  Parser parser(text, m_Nodes, string_bytes_max);
  if (!parser.Run()) {
    m_Nodes.front() = Node{};
    return false;
  }
  m_Text = text;
  return true;
}

const Node &DocumentBase::NodeAt(std::size_t index) const { return At(std::span<const Node>{m_Nodes}, index); }

Kind Value::GetKind() const { return m_Document->NodeAt(m_nIndex).kind; }

std::size_t Value::Size() const {
  const Node &node = m_Document->NodeAt(m_nIndex);
  if (node.kind != Kind::kArray && node.kind != Kind::kObject) {
    return 0;
  }
  std::size_t members = 0;
  const std::size_t end = m_nIndex + node.count;
  std::size_t child = m_nIndex + 1;
  while (child < end) {
    child += m_Document->NodeAt(child).count;
    if (node.kind == Kind::kObject) {
      child += m_Document->NodeAt(child).count;
    }
    ++members;
  }
  return members;
}

std::optional<Value> Value::At(std::size_t position) const {
  const Node &node = m_Document->NodeAt(m_nIndex);
  if (node.kind != Kind::kArray) {
    return std::nullopt;
  }
  const std::size_t end = m_nIndex + node.count;
  std::size_t child = m_nIndex + 1;
  for (std::size_t skipped = 0; child < end; ++skipped) {
    if (skipped == position) {
      return Value(*m_Document, child);
    }
    child += m_Document->NodeAt(child).count;
  }
  return std::nullopt;
}

std::optional<Value> Value::Member(std::string_view key) const {
  const Node &node = m_Document->NodeAt(m_nIndex);
  if (node.kind != Kind::kObject) {
    return std::nullopt;
  }
  const std::size_t end = m_nIndex + node.count;
  for (std::size_t name = m_nIndex + 1; name < end; name += 1 + m_Document->NodeAt(name + 1).count) {
    std::array<char, kKeyBytesMax> text{};
    const Node &name_node = m_Document->NodeAt(name);
    const Decoded decoded = Decode(m_Document->Text().substr(name_node.begin, name_node.length), text);
    if (std::string_view(text.data(), decoded.length) == key) {
      return Value(*m_Document, name + 1);
    }
  }
  return std::nullopt;
}

bool Value::OnlyMembers(std::span<const std::string_view> allowed) const {
  const Node &node = m_Document->NodeAt(m_nIndex);
  if (node.kind != Kind::kObject) {
    return false;
  }
  const std::size_t end = m_nIndex + node.count;
  for (std::size_t name = m_nIndex + 1; name < end; name += 1 + m_Document->NodeAt(name + 1).count) {
    std::array<char, kKeyBytesMax> text{};
    const Node &name_node = m_Document->NodeAt(name);
    const Decoded decoded = Decode(m_Document->Text().substr(name_node.begin, name_node.length), text);
    const std::string_view key(text.data(), decoded.length);
    if (std::ranges::find(allowed, key) == allowed.end()) {
      return false;
    }
  }
  return true;
}

std::optional<std::int64_t> Value::Integer() const {
  const Node &node = m_Document->NodeAt(m_nIndex);
  if (node.kind != Kind::kNumber) {
    return std::nullopt;
  }
  const std::string_view token = m_Document->Text().substr(node.begin, node.length);
  if (token.find_first_of(kNotWhole) != std::string_view::npos) {
    return std::nullopt;
  }
  return WholeNumber<std::int64_t>(token);
}

std::optional<std::size_t> Value::Text(std::span<char> out) const {
  const Node &node = m_Document->NodeAt(m_nIndex);
  if (node.kind != Kind::kString) {
    return std::nullopt;
  }
  const Decoded decoded = Decode(m_Document->Text().substr(node.begin, node.length), out);
  if (!decoded.valid || decoded.length > out.size()) {
    return std::nullopt;
  }
  return decoded.length;
}

std::size_t Value::WrittenBytes() const {
  const Node &node = m_Document->NodeAt(m_nIndex);
  return node.kind == Kind::kString ? node.length : 0;
}

}  // namespace prvsly::json
