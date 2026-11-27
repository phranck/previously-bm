/**
 * @file json_reader.hpp
 * @brief A strict JSON reader for the bodies the admin's requests carry.
 *
 * A body is parsed once into a fixed table of nodes that point into the body's
 * text, so nothing is allocated and nothing is copied until a caller asks for
 * a string. The reader follows RFC 8259's grammar and refuses what it leaves
 * open or what no route needs: a byte order mark, `NaN` and the like, a
 * duplicate key within an object, invalid UTF-8, a lone surrogate, more
 * levels, values or bytes than the limits below allow. Numbers are read as
 * whole numbers within 64 bits; any other number is valid JSON and has no
 * `Integer()`. A request's body is read into a `Document`, whose table holds
 * `kNodesMax` values; a file the admin keeps on the card is read into a
 * `DocumentOf` a table of its own size. Pure, so `json_reader_test.cpp` tests
 * it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_JSON_JSON_READER_HPP_
#define PRVSLY_INTERFACE_ADMIN_JSON_JSON_READER_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::json {

/// The most levels of arrays and objects inside one another: `8`. A body that
/// nests deeper is refused. The parser recurses once per level, so this also
/// bounds its stack.
inline constexpr std::size_t kDepthMax = 8;

/// The most values in one request's body, every array, object, key and string
/// counted: `256`, the table of a `Document`. A body with more is refused.
inline constexpr std::size_t kNodesMax = 256;

/// The most bytes of a string between its quotes, as written: `4096`. A longer
/// string is refused.
inline constexpr std::size_t kStringBytesMax = 4096;

/// The most bytes of an object's key between its quotes, as written: `128`. A
/// longer key is refused.
inline constexpr std::size_t kKeyBytesMax = 128;

/// What a value is.
enum class Kind : std::uint8_t {
  kNull,    ///< `null`.
  kFalse,   ///< `false`.
  kTrue,    ///< `true`.
  kNumber,  ///< A number; `Integer()` reads it if it is a whole number within 64 bits.
  kString,  ///< A string; `Text()` reads it.
  kArray,   ///< An array; `Size()` and `At()` read it.
  kObject,  ///< An object; `Member()` and `OnlyMembers()` read it.
};

/** @brief One value's place in a parsed body. */
struct Node {
  Kind kind = Kind::kNull;       ///< What the value is; `kNull` by default.
  std::size_t begin = 0;         ///< Where its text starts in the body: a string's after its quote; `0` by default.
  std::size_t length = 0;        ///< Its text's bytes: a string's between the quotes, a number's token; `0` for the rest and by default.
  std::size_t count = 1;         ///< This node and all inside it; `1` by default. An object counts a key and its value as two.
};

class DocumentBase;

/** @brief A value in a parsed body. */
class Value {
public:
  /**
   * @brief A value of a document.
   * @param document The document it belongs to; it outlives the value.
   * @param index Its place in the document's nodes, `0` for the root.
   */
  Value(const DocumentBase &document, std::size_t index) : m_Document(&document), m_nIndex(index) {}

  /**
   * @brief What the value is.
   * @return Its kind.
   */
  [[nodiscard]] Kind GetKind() const;

  /**
   * @brief The value of a member of an object.
   * @param key The member's name, as it reads after unescaping.
   * @return The member's value, or `std::nullopt` if the value is no object or
   *         has no such member.
   */
  [[nodiscard]] std::optional<Value> Member(std::string_view key) const;

  /**
   * @brief Whether an object has no member but the ones allowed.
   * @param allowed The names of the members a route reads, as they read after
   *        unescaping.
   * @return `true` if the value is an object and every key is among
   *         @p allowed; `false` for another key or for a value that is no
   *         object.
   */
  [[nodiscard]] bool OnlyMembers(std::span<const std::string_view> allowed) const;

  /**
   * @brief How many elements an array has, or members an object has.
   * @return The count; `0` for any other value.
   */
  [[nodiscard]] std::size_t Size() const;

  /**
   * @brief An element of an array.
   * @param position The element's place, from `0` to `Size() - 1`.
   * @return The element, or `std::nullopt` for an index past the end or a
   *         value that is no array.
   */
  [[nodiscard]] std::optional<Value> At(std::size_t position) const;

  /**
   * @brief A number as a whole number.
   * @return The number if the value is a number written without a fraction or
   *         an exponent and within `int64_t`; `std::nullopt` otherwise.
   */
  [[nodiscard]] std::optional<std::int64_t> Integer() const;

  /**
   * @brief A string as UTF-8, its escapes resolved.
   * @param out Where the characters go, with no terminating NUL. A NUL
   *        written as `\u0000` is a byte of the text like any other.
   * @return The bytes written, from `0` to `out.size()`; `std::nullopt` if
   *         the value is no string or its text does not fit @p out.
   */
  [[nodiscard]] std::optional<std::size_t> Text(std::span<char> out) const;

  /**
   * @brief The bytes a string takes between its quotes, as written.
   *
   * Its text after the escapes takes no more, so a buffer of this size always
   * holds what `Text()` writes.
   *
   * @return The count; `0` for any value that is no string.
   */
  [[nodiscard]] std::size_t WrittenBytes() const;

private:
  const DocumentBase *m_Document;  ///< The document the value belongs to.
  std::size_t m_nIndex;            ///< Its place in the document's nodes.
};

/**
 * @brief A parsed body: a table of values that point into its text.
 *
 * The table belongs to the `DocumentOf` this is part of, which fixes its size.
 * A document is neither copied nor moved, because its view of the table would
 * then point at another document's.
 */
class DocumentBase {
public:
  /// One value's place in the body, as `Node`.
  using Node = json::Node;

  DocumentBase(const DocumentBase &) = delete;             ///< Not copied: the table would be another's.
  DocumentBase &operator=(const DocumentBase &) = delete;  ///< Not copied: the table would be another's.
  DocumentBase(DocumentBase &&) = delete;                  ///< Not moved: the table would be another's.
  DocumentBase &operator=(DocumentBase &&) = delete;       ///< Not moved: the table would be another's.

  /**
   * @brief Parses a body.
   *
   * The body must outlive the document, which points into it. A document that
   * failed to parse holds nothing.
   *
   * @param text The body, any bytes.
   * @param string_bytes_max The most bytes of a string value between its
   *        quotes, as written: `kStringBytesMax` by default, more for a
   *        document from elsewhere whose texts run longer. A key keeps
   *        `kKeyBytesMax` whatever this says.
   * @return `true` if it is one JSON value within the limits and within
   *         `Capacity()` values, `false` for anything else.
   */
  [[nodiscard]] bool Parse(std::string_view text, std::size_t string_bytes_max = kStringBytesMax);

  /**
   * @brief The body's value.
   * @return The root value; of a document that holds nothing, a `null`.
   */
  [[nodiscard]] Value Root() const { return Value(*this, 0); }

  /**
   * @brief A node of the table.
   * @param index Its place, from `0` to `Capacity() - 1`.
   * @return The node.
   */
  [[nodiscard]] const Node &NodeAt(std::size_t index) const;

  /**
   * @brief The body's text.
   * @return The text `Parse()` was given; empty before it.
   */
  [[nodiscard]] std::string_view Text() const { return m_Text; }

  /**
   * @brief How many values a body may hold, every array, object, key and
   *        string counted.
   * @return The size of the table: `kNodesMax` for a `Document`.
   */
  [[nodiscard]] std::size_t Capacity() const { return m_Nodes.size(); }

protected:
  /**
   * @brief A document over a table that its `DocumentOf` owns.
   * @param nodes The table, at least one node; it outlives the document.
   */
  explicit DocumentBase(std::span<Node> nodes) : m_Nodes(nodes) {}

  /** @brief Ends a document; only its `DocumentOf` does. */
  ~DocumentBase() = default;

private:
  std::string_view m_Text;   ///< The body; empty by default.
  std::span<Node> m_Nodes;   ///< The values in the order they appear, in the table of the `DocumentOf`.
};

/**
 * @brief The table of a `DocumentOf`, set up before the `DocumentBase` that
 *        reads it.
 * @tparam NodeCapacity How many values it holds, at least `1`.
 */
template <std::size_t NodeCapacity>
struct NodeTable {
  static_assert(NodeCapacity > 0, "a document holds at least its root");
  std::array<Node, NodeCapacity> m_Nodes{};  ///< The values in the order they appear; each the default `Node` at the start.
};

/**
 * @brief A parsed body with a table of its own size.
 * @tparam NodeCapacity How many values a body may hold, at least `1`:
 *         `kNodesMax` for a request's body (`Document`), more for a file the
 *         admin keeps.
 */
template <std::size_t NodeCapacity>
class DocumentOf : private NodeTable<NodeCapacity>, public DocumentBase {
public:
  /** @brief An empty document, which holds nothing until `Parse()`. */
  DocumentOf() : DocumentBase(NodeTable<NodeCapacity>::m_Nodes) {}

  DocumentOf(const DocumentOf &) = delete;             ///< Not copied, as `DocumentBase`.
  DocumentOf &operator=(const DocumentOf &) = delete;  ///< Not copied, as `DocumentBase`.
  DocumentOf(DocumentOf &&) = delete;                  ///< Not moved, as `DocumentBase`.
  DocumentOf &operator=(DocumentOf &&) = delete;       ///< Not moved, as `DocumentBase`.

  /** @brief Ends the document and its table together. */
  ~DocumentOf() = default;
};

/// A request's body: a document of `kNodesMax` values.
using Document = DocumentOf<kNodesMax>;

}  // namespace prvsly::json

#endif  // PRVSLY_INTERFACE_ADMIN_JSON_JSON_READER_HPP_
