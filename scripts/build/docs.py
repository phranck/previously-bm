#!/usr/bin/env python3
"""Builds the documentation of the modules' interfaces as HTML, one set per
board.

    python3 scripts/build/docs.py [FOLDER]

FOLDER is build/docs unless given; each board's pages go into a folder of
its own in it, pi4/ and pi5/, with index.html to start from. Doxygen reads
the interface headers of the modules a board builds (each module.mk's
"interface", and "raspi" for a module only one board has), with the
documentation gate's Doxyfile, and shows only their public parts. Both
boards' display drivers declare the same names, so a board's set holds its
own, with its RASPPI and Circle's options (scripts/gates/circle_options.py),
so a board's libraries have to be built. Everything else, private headers and
members included, is for those who work on a module, and the gate
(scripts/gates/docs.sh) still requires it documented.

The pages wear Doxygen Awesome (third_party/doxygen-awesome-css) in the
colors of scripts/build/docs.css, with the website's racing board in their
top left corner (scripts/build/docs_logo.py), centered with the name above
the sidebar (scripts/build/docs-layout.js), a search field Command-K or
Control-K reaches (scripts/build/docs-search.js), and Phosphor's duotone
icons (scripts/build/docs_icons.py), set in Inter Tight and, for code, FiraCode
Nerd Font (scripts/build/docs_fonts.py, which fetches them the first time).
Once Doxygen wrote them, scripts/build/docs_html.py sets their code the way
the source sets it and marks a declaration's keywords like a fragment's.
The first page lists the modules, each with what the first line of its
module.mk says it holds.

Needs Doxygen (brew install doxygen, or DOXYGEN set to one).
"""

import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "scripts", "gates"))

import circle_options  # noqa: E402  (beside the gate, which reads the options the same way)
import depends  # noqa: E402  (beside the gate, which reads the modules the same way)
import docs_fonts  # noqa: E402  (beside this file)
import docs_html  # noqa: E402  (beside this file)

# Each board's folder, and its RASPPI.
BOARDS = {"pi4": "4", "pi5": "5"}
DOXYFILE = os.path.join("scripts", "gates", "Doxyfile")
DEFAULT_FOLDER = os.path.join("build", "docs")
# The scripts of ours every page loads, copied beside the pages
# (HTML_EXTRA_FILES) and loaded by header(): the title kept above the
# sidebar, and the search field's keys.
PAGE_SCRIPTS = ("docs-layout.js", "docs-search.js")
# The @font-face rules for the faces (scripts/build/docs_fonts.py), which
# build() writes and Doxygen copies beside the pages with the faces.
FONT_RULES = "docs-fonts.css"
# What the pages leave out of the gate's settings, and what they make.
PAGE_SETTINGS = {
    "GENERATE_HTML": "YES",
    "GENERATE_XML": "NO",
    "EXTRACT_PRIVATE": "NO",
    "EXTRACT_PRIV_VIRTUAL": "NO",
    "EXTRACT_STATIC": "NO",
    "EXTRACT_LOCAL_CLASSES": "NO",
    "EXTRACT_ANON_NSPACES": "NO",
    # A header's page would show its source, private members and all.
    "VERBATIM_HEADERS": "NO",
    # Doxygen Awesome's base layout, as its README asks it of Doxygen 1.9.5
    # and later, with the tree of pages beside them.
    "HTML_EXTRA_STYLESHEET": "third_party/doxygen-awesome-css/doxygen-awesome.css scripts/build/docs-icons.css "
                             "scripts/build/docs.css",
    "HTML_COLORSTYLE": "LIGHT",
    "GENERATE_TREEVIEW": "YES",
    "DISABLE_INDEX": "NO",
    "FULL_SIDEBAR": "NO",
    # The website's racing board in the top left corner (scripts/build/docs_logo.py).
    "PROJECT_LOGO": "scripts/build/docs-logo.svg",
    "HTML_EXTRA_FILES": " ".join(os.path.join("scripts", "build", script) for script in PAGE_SCRIPTS),
    # The few pictures Doxygen draws itself, in the hue of docs.css's color:
    # #555577 is 240 degrees, with little saturation.
    "HTML_COLORSTYLE_HUE": "240",
    "HTML_COLORSTYLE_SAT": "60",
    "HTML_COLORSTYLE_GAMMA": "100",
}
# What a layer's heading on the first page is marked as, before the layer's
# name, so docs.css gives it the layer's icon.
LAYER_ANCHOR = "layer-"
# The file in each layer's folder that introduces the layer, which the first
# page shows under the layer's heading.
LAYER_README = "README.md"
HEADING = "# "
# Where the header loads PAGE_SCRIPTS; $relpath^ is Doxygen's way to the
# pages' folder from any page.
HEAD_END = "</head>"
SCRIPT_TAG = '<script type="text/javascript" src="$relpath^%s"></script>\n'


def header(doxygen, folder):
    """Doxygen's own page header, written by DOXYGEN into FOLDER, with
    PAGE_SCRIPTS loaded in its head; the header's path. Raises RuntimeError
    where the header has no head to load them in.

    Doxygen offers no setting that adds a script, only one for a whole
    header, so this one is made from its default each time rather than kept
    as a copy that a new Doxygen would leave behind."""
    path = os.path.join(folder, "header.html")
    subprocess.run([doxygen, "-w", "html", path, os.path.join(folder, "footer.html"),
                    os.path.join(folder, "doxygen.css")], check=True, capture_output=True)
    with open(path, encoding="utf-8") as page:
        text = page.read()
    if HEAD_END not in text:
        raise RuntimeError("Doxygen's header has no %s to load %s before" % (HEAD_END, ", ".join(PAGE_SCRIPTS)))
    with open(path, "w", encoding="utf-8") as page:
        page.write(text.replace(HEAD_END, "".join(SCRIPT_TAG % script for script in PAGE_SCRIPTS) + HEAD_END, 1))
    return path


def interface_headers(modules, raspi):
    """The interface headers of the modules the board RASPPI builds."""
    headers = []
    for name in sorted(modules):
        module = modules[name]
        if not module.boards or raspi in module.boards:
            headers.extend(sorted(module.interface))
    return headers


def layer_introduction(layer, root=ROOT):
    """What the README in the folder of LAYER, in the tree at ROOT, says,
    without its heading. Raises FileNotFoundError, naming the README, where
    it is missing."""
    path = os.path.join(root, layer, LAYER_README)
    if not os.path.isfile(path):
        raise FileNotFoundError("%s is not there: every layer introduces itself in it"
                                % os.path.relpath(path, root))
    with open(path, encoding="utf-8") as readme:
        lines = readme.read().splitlines()
    if lines and lines[0].startswith(HEADING):
        lines = lines[1:]
    return "\n".join(lines).strip()


def main_page(modules, board, raspi, root=ROOT):
    """The first page of BOARD's set, in Markdown: the modules it builds,
    by layer, each layer introduced by its README in the tree at ROOT, and
    each module with what it holds and its interface headers, the module and
    the headers named as code."""
    lines = ["# The modules of the Pi %s's kernel {#mainpage}" % raspi, "",
             "Each module holds one thing, and these are the headers other code may include. "
             "Everything a module keeps to itself is documented too, for those who work on it.", ""]
    for layer in depends.LAYERS:
        shown = [modules[name] for name in sorted(modules)
                 if depends.layer(name) == layer and modules[name].interface
                 and (not modules[name].boards or raspi in modules[name].boards)]
        if not shown:
            continue
        lines += ["## %s {#%s%s}" % (layer, LAYER_ANCHOR, layer), "", layer_introduction(layer, root), "",
                  "| Module | What it holds | Headers |", "|---|---|---|"]
        lines += ["| `%s` | %s | %s |" % (module.name, module.summary,
                                       ", ".join("`%s`" % os.path.basename(header)
                                                 for header in sorted(module.interface)))
                  for module in shown]
        lines.append("")
    return "\n".join(lines)


def build(doxygen, folder, board, raspi, modules, fonts):
    """Writes BOARD's pages into FOLDER with DOXYGEN, set in the faces at the
    paths FONTS, and rewrites their code (docs_html.py); False if Doxygen
    failed."""
    if os.path.isdir(folder):
        shutil.rmtree(folder)
    os.makedirs(folder)
    headers = interface_headers(modules, raspi)
    with open(os.path.join(ROOT, DOXYFILE), encoding="utf-8") as doxyfile:
        settings = doxyfile.read()
    settings += "".join("%s = %s\n" % pair for pair in PAGE_SETTINGS.items())
    settings += "PREDEFINED += RASPPI=%s\n" % raspi + circle_options.predefined(board)
    with tempfile.TemporaryDirectory(prefix="prvsly-docs-") as scratch:
        first = os.path.join(scratch, "mainpage.md")
        with open(first, "w", encoding="utf-8") as page:
            page.write(main_page(modules, board, raspi))
        settings += "INPUT = %s %s\nUSE_MDFILE_AS_MAINPAGE = %s\nOUTPUT_DIRECTORY = %s\nHTML_OUTPUT = .\n" % (
            first, " ".join(headers), first, folder)
        settings += "HTML_HEADER = %s\n" % header(doxygen, scratch)
        rules = os.path.join(scratch, FONT_RULES)
        with open(rules, "w", encoding="utf-8") as stylesheet:
            stylesheet.write(docs_fonts.face_rules(docs_fonts.FACES))
        settings += "HTML_EXTRA_STYLESHEET += %s\nHTML_EXTRA_FILES += %s\n" % (rules, " ".join(fonts))
        if subprocess.run([doxygen, "-"], input=settings, text=True, cwd=ROOT).returncode != 0:
            return False
    docs_html.rewrite_folder(folder)
    return True


def main(arguments):
    """Builds the pages of both boards."""
    doxygen = os.environ.get("DOXYGEN", "doxygen")
    if shutil.which(doxygen) is None:
        print("No Doxygen (brew install doxygen, or set DOXYGEN).", file=sys.stderr)
        return 2
    folder = os.path.abspath(arguments[0] if arguments else os.path.join(ROOT, DEFAULT_FOLDER))
    modules = depends.read_modules(ROOT, depends.module_roots(ROOT))
    try:
        fonts = [docs_fonts.face_file(face) for face in docs_fonts.FACES]
    except docs_fonts.FontError as error:
        print("docs: %s" % error, file=sys.stderr)
        return 1
    for board, raspi in BOARDS.items():
        try:
            built = build(doxygen, os.path.join(folder, board), board, raspi, modules, fonts)
        except (FileNotFoundError, RuntimeError) as missing:
            print(missing, file=sys.stderr)
            return 2
        if not built:
            return 1
        headers = interface_headers(modules, raspi)
        print("Documentation of %d interface headers for the %s: %s" % (
            len(headers), board, os.path.join(folder, board, "index.html")))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
