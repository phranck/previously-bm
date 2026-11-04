#!/usr/bin/env python3
"""Tests of docs_html.py: an initializer starts at its fragment's left edge,
a lone "=" takes the line after it, a declaration's keywords and built-in
types are marked as a fragment's are, outside links and character references,
and the name in a page's title is marked as code.

    python3 scripts/build/docs_html_test.py
"""

import unittest

import docs_html

LINK = '<a class="code hl_variable" href="#a1">kHeader</a>'
OTHER_LINK = '<a class="code hl_variable" href="#a2">kCapacity</a>'


def initializer(*lines):
    """An initializer's fragment as Doxygen writes it, of LINES."""
    return (docs_html.INITIAL_VALUE + '<div class="fragment">'
            + "\n".join('<div class="line">%s</div>' % line for line in lines) + "\n</div><!-- fragment -->")


class InitializerTest(unittest.TestCase):
    def test_a_padded_first_line_starts_at_the_left_edge(self):
        page = initializer(" " * 38 + "= {", '    <span class="stringliteral">&quot;starting&quot;</span>,', "}")
        self.assertEqual(docs_html.rewrite(page),
                         initializer("= {", '    <span class="stringliteral">&quot;starting&quot;</span>,', "}"))

    def test_a_lone_assign_takes_the_next_line_and_the_rest_keep_their_place_under_it(self):
        page = initializer(" " * 47 + "=", LINK + ".size() +", OTHER_LINK + " * 2")
        self.assertEqual(docs_html.rewrite(page), initializer("= " + LINK + ".size() +", "  " + OTHER_LINK + " * 2"))

    def test_an_initializer_that_is_not_padded_stays(self):
        page = initializer("= {", "    1,", "}")
        self.assertEqual(docs_html.rewrite(page), page)

    def test_a_fragment_that_is_no_initializer_stays(self):
        page = '<div class="fragment"><div class="line">    = {</div>\n</div><!-- fragment -->'
        self.assertEqual(docs_html.rewrite(page), page)


class KeywordTest(unittest.TestCase):
    def test_keywords_and_built_in_types_are_marked_by_their_class(self):
        cell = '<td class="memItemLeft" align="right" valign="top">static constexpr unsigned&#160;</td>'
        self.assertEqual(docs_html.rewrite(cell),
                         '<td class="memItemLeft declaration" align="right" valign="top">'
                         '<span class="keyword">static</span> <span class="keyword">constexpr</span> '
                         '<span class="keywordtype">unsigned</span>&#160;</td>')

    def test_a_template_line_is_marked_around_its_character_references(self):
        line = '<div class="memtemplate">\ntemplate&lt;typename Duration &gt; </div>'
        self.assertEqual(docs_html.rewrite(line),
                         '<div class="memtemplate declaration">\n<span class="keyword">template</span>&lt;'
                         '<span class="keyword">typename</span> Duration &gt; </div>')

    def test_link_text_and_words_that_only_contain_a_keyword_stay(self):
        cell = ('<td class="memItemRight" valign="bottom"><a class="el" href="#a3">operator</a> '
                '(class_name, interval)</td>')
        self.assertEqual(docs_html.rewrite(cell), cell.replace("memItemRight", "memItemRight declaration"))

    def test_text_outside_a_declaration_stays(self):
        paragraph = "<p>A const value of an unsigned type.</p>"
        self.assertEqual(docs_html.rewrite(paragraph), paragraph)

    def test_a_page_rewritten_twice_is_the_page_rewritten_once(self):
        page = (initializer(" " * 47 + "=", LINK, OTHER_LINK) + '<td class="paramtype">const bool&#160;</td>'
                + '<div class="title">kms::Display Class Reference</div>')
        once = docs_html.rewrite(page)
        self.assertEqual(docs_html.rewrite(once), once)


class TitleTest(unittest.TestCase):
    def test_the_name_in_a_title_is_marked_and_the_kind_of_page_is_not(self):
        title = ('<div class="title">prvsly::LogQueue&lt; Capacity &gt; Class Template Reference'
                 '<span class="mlabels"><span class="mlabel">final</span></span></div>')
        self.assertEqual(docs_html.rewrite(title),
                         '<div class="title"><span class="code-name">prvsly::LogQueue&lt; Capacity &gt;</span> '
                         'Class Template Reference<span class="mlabels"><span class="mlabel">final</span></span></div>')

    def test_a_member_list_and_a_file_are_marked(self):
        self.assertEqual(docs_html.rewrite('<div class="title">WatchEvent Member List</div>'),
                         '<div class="title"><span class="code-name">WatchEvent</span> Member List</div>')
        self.assertEqual(docs_html.rewrite('<div class="title">core1_watch.hpp File Reference</div>'),
                         '<div class="title"><span class="code-name">core1_watch.hpp</span> File Reference</div>')

    def test_a_title_that_names_no_code_stays(self):
        for title in ('<div class="title">Class List</div>', "<div class=\"title\">The modules of the Pi 5's kernel </div>"):
            self.assertEqual(docs_html.rewrite(title), title)


if __name__ == "__main__":
    unittest.main()
