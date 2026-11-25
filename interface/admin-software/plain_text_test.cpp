/**
 * @file plain_text_test.cpp
 * @brief Tests the text of a piece of HTML as one paragraph (`plain_text.hpp`), against what Python's `lookup.plain_text()` makes of the same markup.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-software/plain_text.hpp"

#include <cstddef>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::CollapsedSpaces;
using prvsly::admin::FirstCodePoints;
using prvsly::admin::IsPythonSpace;
using prvsly::admin::kCutMark;
using prvsly::admin::PlainText;
using prvsly::test::Check;

constexpr const char *kName = "plain text";
constexpr std::size_t kRoomy = 500;  ///< A limit no text here reaches: `500`, a description's.

/** @brief Tags part words where they should, and nowhere else (`test_a_line_break_in_the_description_stays_a_space_between_words`). */
void TestTags() {
  Check(PlainText("Nebula Second Edition<br>June 1994<br/>Version 2.0<p>Thank you</p>", kRoomy) == "Nebula Second Edition June 1994 Version 2.0 Thank you", kName,
        "a line break and a paragraph part words");
  Check(PlainText("<b>bold</b>er <A HREF=\"x>y\">link</A>", kRoomy) == "bolder link", kName, "any other tag joins words, and a quoted `>` ends no tag");
  Check(PlainText("one<BR >two<Div class='a'>three</DIV>", kRoomy) == "one two three", kName, "a parting tag in any case and with attributes");
  Check(PlainText("a<!-- <br> -->b<!DOCTYPE html>c<?x?>d", kRoomy) == "abcd", kName, "a comment, a declaration and an instruction are dropped whole");
  Check(PlainText("1 < 2 <3 a<", kRoomy) == "1 < 2 <3 a<", kName, "a `<` that starts no tag stays");
  Check(PlainText("a<!-- open", kRoomy) == "a", kName, "a comment left open runs to the end");
}

/** @brief Character references, as `html.unescape()` resolves them. */
void TestReferences() {
  Check(PlainText("a&amp;b &lt;c&gt; &quot;d&quot; &apos;e&apos;", kRoomy) == "a&b <c> \"d\" 'e'", kName, "the named references a description uses");
  Check(PlainText("a&ampb &apos", kRoomy) == "a&b &apos", kName, "a legacy name needs no `;`, and `&apos` does");
  Check(PlainText("&#65;&#x42;&#X43 &#0;&#xD800;&#1114112;", kRoomy) == "ABC \xEF\xBF\xBD\xEF\xBF\xBD\xEF\xBF\xBD", kName,
        "numeric references, and U+FFFD for nul, a surrogate and a number past Unicode");
  Check(PlainText("a&#1;b&#x7F;c&#9;d", kRoomy) == "abc d", kName, "a control stands for nothing, and a tab is white space");
  Check(PlainText("&zzz; &# &#x; & x", kRoomy) == "&zzz; &# &#x; & x", kName, "an `&` that starts no reference resolved here stays");
  Check(PlainText("a&nbsp;&nbsp;b\xC2\xA0" "c", kRoomy) == "a b c", kName, "a no-break space collapses as Python's `split()` collapses it");
}

/** @brief White space, and the cut (`test_the_description_is_plain_text`). */
void TestSpacesAndCut() {
  Check(IsPythonSpace(U'\x1C') && IsPythonSpace(U'\x3000') && IsPythonSpace(U'\x85') && !IsPythonSpace(U'\x200B') && !IsPythonSpace(U'x'), kName,
        "white space as Python's `str.split()` takes it");
  Check(CollapsedSpaces("  a \t\n b  ") == "a b" && CollapsedSpaces("\xFF a").substr(0, 1) == "\xFF", kName, "runs of white space are one space, and a malformed byte stays");
  Check(FirstCodePoints("\xC3\xA9t\xC3\xA9", 2) == "\xC3\xA9t" && FirstCodePoints("ab", 5) == "ab", kName, "a text cut by code points");
  Check(PlainText("one two three four", 12) == std::string{"one two"} + std::string{kCutMark}, kName, "a long text is cut before its last space and closed with an ellipsis");
  Check(PlainText("onetwothreefour", 5) == std::string{"onet"} + std::string{kCutMark}, kName, "a long word without a space is cut in it");
  Check(PlainText("one two three", 13) == "one two three", kName, "a text at its limit stays whole");
}

}  // namespace

int main() {
  TestTags();
  TestReferences();
  TestSpacesAndCut();
  return prvsly::test::Finish();
}
