#!/usr/bin/env python3
"""Sets the code on the pages Doxygen wrote (scripts/build/docs.py) the way
the source sets it, and marks it the way Doxygen marks a code fragment.

    python3 scripts/build/docs_html.py FOLDER

Every page in FOLDER is rewritten in place:

- An initializer, the code after "Initial value:", starts at the left edge
  of its fragment. Doxygen pads its first line to the column its "=" has in
  the source and moves the lines after it left by their common indentation,
  so the first line stands far to the right of the rest. A first line that
  holds the "=" alone takes the line after it, and the lines after that move
  right by as much, so they keep their place under it.
- A declaration's keywords, in a prototype, a template line, an entry of a
  member overview and a parameter's type or default, are marked as
  span.keyword, and its built-in types as span.keywordtype, the classes of a
  code fragment. The element that holds the declaration gets the class
  DECLARATION_CLASS as well, by which scripts/build/docs.css colors its
  code like a fragment's. Text in a link is not marked: a link names a
  declaration of ours.
- The name in a page's title, such as "kms::Display" in "kms::Display Class
  Reference", is marked with CODE_NAME_CLASS, so docs.css sets it in the
  code face and the rest of the title in the text's.
"""

import os
import re
import sys

# Doxygen's English label before an initializer's fragment.
INITIAL_VALUE = "<b>Initial value:</b>"
INITIALIZER = re.compile(re.escape(INITIAL_VALUE) + r'<div class="fragment">.*?<!-- fragment -->', re.S)
LINE = re.compile(r'<div class="line">(.*?)</div>', re.S)
LINE_END = "</div>"
ASSIGN = "="
# What a first line that holds the "=" alone becomes before the line after it.
JOINED_ASSIGN = ASSIGN + " "
SPACE = " "

# The elements Doxygen writes a declaration's code into, outside a fragment,
# by their tag, their class and the rest of their opening tag, their code and
# their closing tag.
DECLARATION = re.compile(
    r'<(td|div|span) class="(memname|memtemplate|memTemplParams|memItemLeft|memItemRight|paramtype|paramdefval)"'
    r'([^>]*>)(.*?)(</\1>)', re.S)
# The class each of them gets beside its own; docs.css names it.
DECLARATION_CLASS = "declaration"
# A tag or a character reference, which are left as they are; what lies
# between them is text.
MARKUP = re.compile(r'(<[^>]*>|&[#\w]+;)')
# The elements whose text is not marked: a link, and a mark already made.
UNMARKED_OPEN = re.compile(r'<(a|span)\b')
UNMARKED_CLOSE = re.compile(r'</(a|span)>')
# C++'s fundamental types ([basic.fundamental]) and the placeholder auto,
# which stand where a type stands.
KEYWORD_TYPES = ("auto", "bool", "char", "char8_t", "char16_t", "char32_t", "double", "float", "int", "long",
                 "short", "signed", "unsigned", "void", "wchar_t")
# C++'s other keywords and literals that a declaration can hold, with the
# identifiers final and override, which act as keywords where they stand.
KEYWORDS = ("alignas", "alignof", "class", "concept", "const", "consteval", "constexpr", "constinit", "decltype",
            "default", "delete", "enum", "explicit", "extern", "false", "final", "friend", "inline", "mutable",
            "namespace", "noexcept", "nullptr", "operator", "override", "private", "protected", "public", "requires",
            "sizeof", "static", "static_assert", "struct", "template", "this", "thread_local", "true", "typedef",
            "typename", "union", "using", "virtual", "volatile")
# The classes a code fragment marks them with.
KEYWORD_TYPE_CLASS = "keywordtype"
KEYWORD_CLASS = "keyword"
CLASS_OF = dict([(word, KEYWORD_TYPE_CLASS) for word in KEYWORD_TYPES] + [(word, KEYWORD_CLASS) for word in KEYWORDS])
WORD = re.compile(r"\b(%s)\b" % "|".join(sorted(CLASS_OF, key=len, reverse=True)))
MARK = '<span class="%s">%s</span>'
PAGE_SUFFIX = ".html"

# A page's title that names code, by what Doxygen writes after the name:
# the page's opening, the name, and what kind of page it is. A name begins
# with no tag, so a name marked already is left alone.
TITLE = re.compile(r'(<div class="title">)([^<].*?)( (?:(?:Class|Struct|Union|Namespace|File|Directory)'
                   r'(?: Template)? Reference|Member List))')
# The class of the name in it; docs.css names it.
CODE_NAME_CLASS = "code-name"


def tidy_initializer(fragment):
    """FRAGMENT, an initializer's fragment as Doxygen writes it, with its first
    line at the left edge. Unchanged where the first line is not padded or
    does not begin with the "="."""
    lines = list(LINE.finditer(fragment))
    if not lines:
        return fragment
    first = lines[0].group(1).lstrip(SPACE)
    if first == lines[0].group(1) or not first.startswith(ASSIGN):
        return fragment
    # Each edit is (start, end, text), applied from the last to the first so
    # the offsets of the ones before it hold.
    if first == ASSIGN and len(lines) > 1 and not lines[1].group(1).startswith(SPACE):
        edits = [(lines[0].start(1), lines[1].end(), JOINED_ASSIGN + lines[1].group(1) + LINE_END)]
        edits += [(line.start(1), line.start(1), SPACE * len(JOINED_ASSIGN)) for line in lines[2:]]
    else:
        edits = [(lines[0].start(1), lines[0].end(1), first)]
    for start, end, text in sorted(edits, reverse=True):
        fragment = fragment[:start] + text + fragment[end:]
    return fragment


def mark_keywords(code):
    """CODE, a declaration's HTML, with each keyword and built-in type in its
    text marked by its class. Text inside a link or a span stays as it is."""
    pieces = []
    depth = 0
    for piece in MARKUP.split(code):
        if UNMARKED_OPEN.match(piece):
            depth += 1
        elif UNMARKED_CLOSE.match(piece):
            depth -= 1
        elif depth == 0 and not MARKUP.fullmatch(piece):
            piece = WORD.sub(lambda word: MARK % (CLASS_OF[word.group(1)], word.group(1)), piece)
        pieces.append(piece)
    return "".join(pieces)


def rewrite(page):
    """PAGE, the HTML of one of Doxygen's pages, with its initializers tidied,
    its declarations classed and marked, and the name in its title marked."""
    page = INITIALIZER.sub(lambda found: tidy_initializer(found.group(0)), page)
    page = TITLE.sub(lambda found: found.group(1) + MARK % (CODE_NAME_CLASS, found.group(2)) + found.group(3), page)
    return DECLARATION.sub(lambda found: '<%s class="%s %s"%s%s%s' % (
        found.group(1), found.group(2), DECLARATION_CLASS, found.group(3), mark_keywords(found.group(4)),
        found.group(5)), page)


def rewrite_folder(folder):
    """Rewrites every page in FOLDER in place; how many changed."""
    changed = 0
    for name in sorted(os.listdir(folder)):
        if not name.endswith(PAGE_SUFFIX):
            continue
        path = os.path.join(folder, name)
        with open(path, encoding="utf-8") as page:
            text = page.read()
        tidied = rewrite(text)
        if tidied != text:
            with open(path, "w", encoding="utf-8") as page:
                page.write(tidied)
            changed += 1
    return changed


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print(__doc__, file=sys.stderr)
        sys.exit(2)
    rewrite_folder(sys.argv[1])
