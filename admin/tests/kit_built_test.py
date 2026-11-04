#!/usr/bin/env python3
"""Tests that the files generated from the kit and the interface are what their sources say.

    python3 admin/tests/kit_built_test.py

`admin/interface/nextstep.css`, `nextstep.js` and `elements.d.ts` are made by
design/build.py out of `design/kit/`, and `admin/web/` is made by
admin/build_web.py out of `admin/interface/`. A generated file that somebody
edits by hand is a change the next build throws away without saying so, and
this is what says so. The web comparison runs esbuild and node, which the
build needs as well; where either is missing the comparison fails, because
there is then nothing the committed files were checked against.

Only Python's standard library is needed (docs/adr/0008).
"""

import importlib.util
import json
import pathlib
import re
import shutil
import sys
import tempfile
import unittest

ADMIN = pathlib.Path(__file__).resolve().parent.parent
ROOT = ADMIN.parent
# Where the interface is written, and what the browser is given.
INTERFACE = ADMIN / "interface"
WEB_ROOT = ADMIN / "web"
# The two builders.
WEB_BUILDER = ADMIN / "build_web.py"
KIT_BUILDER = ROOT / "design" / "build.py"
# Where the kit's sources are.
KIT_SOURCES = ROOT / "design" / "kit"
# Every language the interface speaks, by the name of its catalog, English first
# because the others are measured against it.
LANGUAGES = ("en", "de", "fr", "it", "es", "sv")
# The language every other falls back to.
ENGLISH = "en"
# One entry of a catalog: a quoted key, a colon, a quoted sentence.
CATALOG_ENTRY = re.compile(r'^\s*"([^"]+)":\s*"(.*)",\s*$')
# How long a sentence has to be before finding it in the script says which
# catalog it came from. Shorter ones read the same in several languages or turn
# up inside the code itself.
SENTENCE_LENGTH = 40
# A picture the kit's stylesheet points at, by the name of its file.
NAMED_PICTURE = re.compile(r'url\("parts/([^"]+)"\)')
# The fewest pictures the stylesheet names, so the check cannot pass on none.
PICTURES_AT_LEAST = 20
# A face a stylesheet ships, by the family its `@font-face` rule gives it.
SHIPPED_FAMILY = re.compile(r'@font-face\s*\{[^}]*font-family:\s*"([^"]+)"', re.S)
# A `@font-face` rule, which names the family it ships rather than one a rule draws in.
FONT_FACE_RULE = re.compile(r"@font-face\s*\{[^}]*\}", re.S)
# Where a rule sets a face: a `font` shorthand or a `font-family`. The
# lookbehind keeps out a custom property such as `--font`.
SETS_A_FACE = re.compile(r"(?<![\w-])font(-family)?\s*:\s*([^;}]+)")
# A custom property and its value, as the stylesheets declare them.
TOKEN = re.compile(r"(--[\w-]+)\s*:\s*([^;}]+)")
# A whole value that is one custom property and nothing else.
ONE_TOKEN = re.compile(r"var\((--[\w-]+)\)")
# A custom property a script names in a style it writes, without a fallback.
NAMED_BY_A_SCRIPT = re.compile(r"var\((--[\w-]+)\)")
# A custom property a script sets on an element itself.
SET_BY_A_SCRIPT = re.compile(r"setProperty\(\s*[\"'](--[\w-]+)[\"']")
# What the kit's own scripts build, by the class they put on it.
BUILT_BY_THE_KIT = re.compile(r'class(?:Name)?\s*=\s*"([a-z][a-z0-9 -]*)"')
# The first thing a rule matches on, which decides whether it reaches into
# somebody else's element or only into its own.
FIRST_OF_A_SELECTOR = re.compile(r"^\s*([.#\w\[][^\s,{>+~]*)", re.M)
# One selector of a rule that gives a button its pressed look.
PRESSED_BUTTON = re.compile(r"\bbutton\b[^,{]*:active")
# What a rule that presses a button has to leave out.
DISABLED_EXCLUSION = ":not(:disabled)"
# The fewest classes the kit's scripts build, so the check cannot pass on none.
KIT_CLASSES_AT_LEAST = 10
# Each vendored file of the library, and where the package that package.json
# brings keeps the same file.
VENDORED = {
    "xterm.js": "@xterm/xterm/lib/xterm.js",
    "xterm-addon-fit.js": "@xterm/addon-fit/lib/addon-fit.js",
}
# The line a package puts at its foot to name a map the web folder does not hold.
SOURCE_MAP_LINE = re.compile(r"\n?//# sourceMappingURL=\S+\s*$")


def load(name, path):
    """The module at PATH, loaded from where it lives. It writes nothing when imported."""
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    sys.modules[name] = module
    spec.loader.exec_module(module)
    return module


def catalog(language):
    """Every entry of one language, a dict from key to sentence, read out of `interface/lang/`.

    The catalogs are read as text, because one entry per line is all that needs
    to be understood.
    """
    text = (INTERFACE / "lang" / ("%s.js" % language)).read_text(encoding="utf-8")
    found = {}
    for line in text.splitlines():
        match = CATALOG_ENTRY.match(line)
        if match:
            found[match.group(1)] = match.group(2)
    return found


def without_comments(text):
    """TEXT with its CSS comments taken out."""
    return re.sub(r"/\*.*?\*/", "", text, flags=re.S)


class KitBuiltTest(unittest.TestCase):
    """The files design/build.py writes are what the kit's sources say."""

    @classmethod
    def setUpClass(cls):
        """Loads the kit's builder."""
        cls.build = load("kit_build", KIT_BUILDER)

    def test_stylesheet(self):
        """The stylesheet is what the kit says; run design/build.py otherwise."""
        self.assertEqual((INTERFACE / "nextstep.css").read_text(encoding="utf-8"), self.build.stylesheet())

    def test_script(self):
        """The script is what the kit says; run design/build.py otherwise."""
        self.assertEqual((INTERFACE / "nextstep.js").read_text(encoding="utf-8"), self.build.script())

    def test_tag_map(self):
        """The tag map for the type checker is what the kit says."""
        self.assertEqual((INTERFACE / "elements.d.ts").read_text(encoding="utf-8"), self.build.elements())

    def test_every_picture_the_kit_names_is_served(self):
        """A picture name with no file in web/parts is an icon that never appears."""
        named = NAMED_PICTURE.findall(self.build.stylesheet())
        self.assertGreater(len(named), PICTURES_AT_LEAST)
        self.assertEqual([], [name for name in named if not (self.build.PARTS / name).is_file()])

    def test_every_face_the_interface_draws_in_is_one_it_ships(self):
        """The first family of a rule is one the stylesheets ship themselves, because a face
        named from the machine is a different face on every machine."""
        css = without_comments(self.build.stylesheet() + (INTERFACE / "app.css").read_text(encoding="utf-8"))
        shipped = set(SHIPPED_FAMILY.findall(css))
        self.assertIn("Inconsolata", shipped)
        tokens = dict(TOKEN.findall(css))
        drawn = set()
        for prefix, value in SETS_A_FACE.findall(FONT_FACE_RULE.sub("", css)):
            listed = self.families(not prefix, value)
            if listed:
                drawn.add(self.first_family(listed, tokens))
        self.assertGreater(len(drawn), 1)
        self.assertEqual([], sorted(drawn - shipped))

    @staticmethod
    def families(shorthand, value):
        """The list of families a declaration sets, or None where it sets none.

        SHORTHAND is True for `font` and False for `font-family`; VALUE is what
        the declaration says. The `font` shorthand ends in the families and
        states a size before them.
        """
        if not shorthand:
            return value.strip()
        words = value.split()
        for index, word in enumerate(words):
            if re.search(r"\d|var\(", word):
                return " ".join(words[index + 1:])
        return None

    @staticmethod
    def first_family(listed, tokens):
        """The family LISTED draws in, following a custom property of TOKENS to its value."""
        first = listed.split(",")[0].strip()
        token = ONE_TOKEN.fullmatch(first)
        while token:
            first = tokens[token.group(1)].split(",")[0].strip()
            token = ONE_TOKEN.fullmatch(first)
        return first.strip('"')

    def test_every_property_a_script_names_is_declared(self):
        """A `var(--name)` a kit script writes into a style is declared somewhere."""
        script = self.build.script()
        named = set(NAMED_BY_A_SCRIPT.findall(script))
        self.assertTrue(named)
        sheets = without_comments(self.build.stylesheet() + (INTERFACE / "app.css").read_text(encoding="utf-8"))
        declared = set(dict(TOKEN.findall(sheets))) | set(SET_BY_A_SCRIPT.findall(script))
        self.assertEqual([], sorted(named - declared))

    def test_every_part_of_the_kit_has_a_source(self):
        """A part named in the table has a stylesheet or a script."""
        for name, _, _ in self.build.KIT_PARTS:
            self.assertTrue(self.build.source(name, "css") or self.build.source(name, "js"), name)

    def test_every_element_it_defines_is_in_its_own_part(self):
        """A class named in the table is in the source named beside it."""
        for name, tags, _ in self.build.KIT_PARTS:
            script = self.build.source(name, "js")
            for _, class_name in tags:
                self.assertIn("class %s " % class_name, script, (name, class_name))

    @staticmethod
    def kit_classes():
        """Every class the kit's scripts put on an element, a set."""
        found = set()
        for source in KIT_SOURCES.glob("*.js"):
            for names in BUILT_BY_THE_KIT.findall(source.read_text(encoding="utf-8")):
                found.update(names.split())
        return found

    def test_the_kit_builds_things_this_can_name(self):
        """Says the two class checks measure something at all."""
        self.assertGreater(len(self.kit_classes()), KIT_CLASSES_AT_LEAST)
        self.assertIn("panel", self.kit_classes())

    def test_this_interface_names_nothing_the_kit_builds(self):
        """A bare rule for a class the kit puts on its own elements reaches inside them."""
        ours = without_comments((INTERFACE / "app.css").read_text(encoding="utf-8"))
        theirs = self.kit_classes()
        reaching = set()
        for block in ours.split("}"):
            selector = block.split("{")[0]
            if not selector.strip():
                continue
            for first in FIRST_OF_A_SELECTOR.findall(selector):
                if first.startswith(".") and first[1:] in theirs:
                    reaching.add(first)
        self.assertEqual([], sorted(reaching))

    def test_a_disabled_button_never_looks_pressed(self):
        """WebKit and Chromium both match `:active` on a disabled button while the mouse is held
        on it, though no click follows, so every rule that presses a button leaves a disabled one out."""
        pressing = []
        sheets = without_comments(self.build.stylesheet() + (INTERFACE / "app.css").read_text(encoding="utf-8"))
        for block in sheets.split("}"):
            selector = block.split("{")[0]
            pressing += [one.strip() for one in selector.split(",") if PRESSED_BUTTON.search(one)]
        self.assertTrue(pressing)
        self.assertEqual([], [one for one in pressing if DISABLED_EXCLUSION not in one])

    def test_a_tile_that_can_be_carried_carries_a_name(self):
        """The dock remembers where a tile was put under that tile's name."""
        markup = (INTERFACE / "index.html").read_text(encoding="utf-8")
        dock = re.search(r"<nx-dock\b[^>]*>(.*?)</nx-dock>", markup, re.S)
        self.assertTrue(dock)
        for tile in re.findall(r"<nx-tile\b[^>]*>", dock.group(1), re.S):
            if re.search(r"\bfixed\b", tile):
                continue
            self.assertRegex(tile, r'\bname="[^"]+"')


class WebBuiltTest(unittest.TestCase):
    """The files admin/build_web.py writes are what the interface says, and nothing of the workshop."""

    @classmethod
    def setUpClass(cls):
        """Builds the interface into a folder of its own and keeps what came out."""
        for tool in ("esbuild", "node"):
            if shutil.which(tool) is None:
                raise AssertionError("%s is not on this machine" % tool)
        cls.build = load("web_build", WEB_BUILDER)
        cls.scratch = tempfile.mkdtemp(prefix="previously-web-")
        cls.built = cls.build.build(pathlib.Path(cls.scratch))
        cls.markup = (WEB_ROOT / "index.html").read_text(encoding="utf-8")

    @classmethod
    def tearDownClass(cls):
        """Removes the folder the build was written to."""
        shutil.rmtree(cls.scratch)

    def test_what_is_served_is_what_the_sources_say(self):
        """The three files in web/ are what a build writes now; run python3 admin/build_web.py."""
        for name in ("index.html", "previously.js", "previously.css"):
            self.assertEqual((WEB_ROOT / name).read_text(encoding="utf-8"), self.built[name], name)

    def test_every_catalog_served_is_what_the_sources_say(self):
        """And nothing else is in their folder."""
        folder = WEB_ROOT / self.build.CATALOGS
        served = {path.relative_to(WEB_ROOT).as_posix(): path.read_text(encoding="utf-8") for path in sorted(folder.iterdir())}
        expected = {name: text for name, text in self.built.items() if name.startswith(self.build.CATALOGS + "/")}
        self.assertEqual(expected, served)

    def test_the_sources_are_not_served(self):
        """A comment in the sources is a paragraph about a decision and reaches no browser."""
        for name in ("app.js", "strings.js", "terminal.js", "nextstep.js", "nextstep.css", "app.css"):
            self.assertFalse((WEB_ROOT / name).exists(), name)
        self.assertEqual([], list((WEB_ROOT / self.build.CATALOGS).glob("*.js")))

    def test_the_script_carries_english_and_no_other_language(self):
        """English is what every other language falls back to; the rest are fetched by whoever reads them."""
        script = self.built["previously.js"]
        english = catalog(ENGLISH)
        self.assertEqual([], [line for line in english.values() if len(line) >= SENTENCE_LENGTH and line not in script])
        for language in LANGUAGES:
            if language == ENGLISH:
                continue
            own = [line for line in catalog(language).values() if len(line) >= SENTENCE_LENGTH and line not in english.values()]
            self.assertTrue(own, language)
            self.assertEqual([], [line for line in own if line in script], language)

    def test_every_other_language_is_a_file_of_its_own(self):
        """One file per language, saying what its source says, on one line."""
        names = sorted(name for name in self.built if name.startswith(self.build.CATALOGS + "/"))
        self.assertEqual(sorted("%s/%s.json" % (self.build.CATALOGS, language) for language in LANGUAGES if language != ENGLISH), names)
        for name in names:
            language = pathlib.PurePosixPath(name).stem
            self.assertEqual(catalog(language), json.loads(self.built[name]), language)
            self.assertNotIn("\n", self.built[name], language)

    def test_nothing_served_carries_a_comment_of_ours(self):
        """One line in the markup says where the files came from; the rest was a note to ourselves."""
        self.assertEqual(1, self.built["index.html"].count("<!--"))
        self.assertIn("Built by admin/build_web.py", self.built["index.html"])
        self.assertNotIn("The NeXTSTEP kit", self.built["previously.js"])
        self.assertNotIn("Generated by design/build.py", self.built["previously.css"])

    def test_the_vendor_license_survives_being_bundled(self):
        """The vendor stylesheet's notice is kept, and its text is served beside the library."""
        self.assertIn("@license MIT", self.built["previously.css"])
        self.assertTrue((WEB_ROOT / "vendor" / "LICENSE").is_file())

    def test_the_library_names_no_map(self):
        """A `sourceMappingURL` to a map that is not vendored is a 404 on every load."""
        for name in VENDORED:
            self.assertNotIn("sourceMappingURL", (WEB_ROOT / "vendor" / name).read_text(encoding="utf-8"), name)

    def test_the_library_is_the_release_its_types_come_from(self):
        """The copy in web/vendor is the package's own file, with the map line taken off.

        Skipped for a file whose package `npm ci` has not put into node_modules.
        """
        for name, package_file in VENDORED.items():
            packaged = ADMIN / "node_modules" / package_file
            if not packaged.is_file():
                continue
            theirs = SOURCE_MAP_LINE.sub("", packaged.read_text(encoding="utf-8"))
            ours = (WEB_ROOT / "vendor" / name).read_text(encoding="utf-8")
            self.assertEqual(theirs.rstrip("\n"), ours.rstrip("\n"), name)

    def test_the_page_names_an_icon_the_service_has(self):
        """The page names its mark, and the file it names is served."""
        icons = re.findall(r'<link rel="icon" href="([^"]+)"', self.markup)
        self.assertEqual(["parts/favicon.ico"], icons)
        self.assertTrue((WEB_ROOT / icons[0]).is_file())

    def test_the_page_asks_for_three_files(self):
        """One stylesheet, the vendor library, and everything of ours, in that order."""
        self.assertEqual(["previously.css"], re.findall(r'<link rel="stylesheet" href="([^"]+)"', self.markup))
        self.assertEqual(["vendor/xterm.js", "vendor/xterm-addon-fit.js", "previously.js"], re.findall(r'<script src="([^"]+)"', self.markup))
        self.assertLess(self.markup.index("vendor/xterm.js"), self.markup.index("previously.js"))

    def test_nothing_is_left_inline(self):
        """No script sits in the markup."""
        self.assertNotIn("<script>", self.markup)

    def test_the_bundle_keeps_itself_to_itself(self):
        """Wrapped in a function, so no name in it is a global."""
        self.assertTrue(self.built["previously.js"].startswith("(()=>{"))

    def test_no_class_carries_two_rule_blocks(self):
        """A class declared in two stylesheets takes the look of whichever block was read last."""
        block = re.compile(r"([^{}]+)\{[^{}]*\}", re.DOTALL)
        simple = re.compile(r"^\.[a-zA-Z][\w-]*$")
        seen = {}
        for sheet in sorted(INTERFACE.glob("*.css")):
            text = without_comments(sheet.read_text(encoding="utf-8"))
            for rule in block.finditer(text):
                for selector in rule.group(1).split(","):
                    selector = selector.strip()
                    if simple.match(selector):
                        seen.setdefault(selector, []).append(sheet.name)
        twice = {name: sheets for name, sheets in seen.items() if len(sheets) > 1}
        self.assertEqual({}, twice)

    def test_the_names_inside_are_shortened(self):
        """Minifying mangles the names, which is the reason nothing outside may reach in."""
        for name in ("askForPassword", "drawTheChoices", "editConfiguration"):
            self.assertNotIn(name, self.built["previously.js"], name)


if __name__ == "__main__":
    unittest.main()
