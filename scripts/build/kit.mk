#
# The menu's kit, generated out of the files of admin/web as four headers in
# build/generated/: its values (kit_tokens.py), its edges (kit_edges.py),
# its pictures (kit_pictures.py) and its face (kit_faces.py), and with them the F12 menu's layout (f12_layout.py), out of the approved
# mockup as WebKit lays it out (docs/f12-mockup/layout.json).
# Every build that compiles interface/nextstep/ puts the
# folder on its include path and makes the headers before it compiles;
# "make check" makes them before clang-tidy reads the sources that include
# them.
#
# Each header is written only when it would change, so a rule that runs
# again leaves what includes it as it was.
#
# The pinned files are read out of a local checkout of phranck/previously
# with git, at the pinned commit and held to their digests
# (scripts/build/interface_kit.py), with no network. PRVSLY_KIT_REPO on the
# command line names it, a path from this tree's root or an absolute one,
# and every recipe and every test sees it, as the environment's. Without it
# the checkout is the git repository this tree lies in, where that holds the
# kit's design/ folder, and the build stops naming PRVSLY_KIT_REPO where it
# doesn't.
#

export PRVSLY_KIT_REPO
PRVSLY_GENERATED := build/generated
PRVSLY_GENERATED_INCLUDE := -I $(PRVSLY_GENERATED)
PRVSLY_KIT_TOKENS := $(PRVSLY_GENERATED)/prvsly_kit_tokens.hpp
PRVSLY_KIT_EDGES := $(PRVSLY_GENERATED)/prvsly_kit_edges.hpp
PRVSLY_KIT_PICTURES := $(PRVSLY_GENERATED)/prvsly_kit_pictures.hpp
PRVSLY_KIT_FACES := $(PRVSLY_GENERATED)/prvsly_kit_faces.hpp
PRVSLY_F12_LAYOUT := $(PRVSLY_GENERATED)/prvsly_f12_layout.hpp
PRVSLY_KIT_HEADERS := $(PRVSLY_KIT_TOKENS) $(PRVSLY_KIT_EDGES) $(PRVSLY_KIT_PICTURES) $(PRVSLY_KIT_FACES) $(PRVSLY_F12_LAYOUT)
# What each header is made from besides its own script: the files of the
# interface it reads, so a change to one makes the headers again.
PRVSLY_KIT_INPUTS := scripts/build/interface_kit.py $(shell find admin/web -type f)

$(PRVSLY_KIT_TOKENS): scripts/build/kit_tokens.py $(PRVSLY_KIT_INPUTS)
	@echo "  GEN   $@"
	@python3 $< $@

$(PRVSLY_KIT_EDGES): scripts/build/kit_edges.py scripts/build/kit_tokens.py $(PRVSLY_KIT_INPUTS)
	@echo "  GEN   $@"
	@python3 $< $@

$(PRVSLY_KIT_PICTURES): scripts/build/kit_pictures.py scripts/build/svg_pictures.py scripts/build/kit_tokens.py $(PRVSLY_KIT_INPUTS)
	@echo "  GEN   $@"
	@python3 $< $@

$(PRVSLY_KIT_FACES): scripts/build/kit_faces.py scripts/build/kit_tokens.py $(PRVSLY_KIT_INPUTS)
	@echo "  GEN   $@"
	@python3 $< $@

$(PRVSLY_F12_LAYOUT): scripts/build/f12_layout.py docs/f12-mockup/layout.json
	@echo "  GEN   $@"
	@python3 $< docs/f12-mockup/layout.json $@
