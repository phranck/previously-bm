#
# The menu's kit, generated out of the files of previously-admin/web as four headers in
# build/generated/: its values (kit_tokens.py), its edges (kit_edges.py),
# its pictures (kit_pictures.py) and its face (kit_faces.py), and the numbers
# its lamps are drawn by (kit_meters.py). With them
# come the Control Board's layout (f12_layout.py), out of the approved mockup as
# WebKit lays it out (docs/f12-mockup/layout.json), the parts of NeXTSTEP's
# screen the kernel looks for (screen_parts.py), the NeXTdimension's ROM
# (dimension_rom.py), the boot screen's photos of the NeXT
# (boot_photos.py), out of interface/boot/photos/, and the Network panel's
# map of the world (world_map.py), out of interface/f12/map/. Every build that compiles
# interface/nextstep/ puts the folder on its include path and makes the
# headers before it compiles; "make check" makes them before clang-tidy reads
# the sources that include them.
#
# Each header is written only when it would change, so a rule that runs
# again leaves what includes it as it was.
#

PRVSLY_GENERATED := build/generated
PRVSLY_GENERATED_INCLUDE := -I $(PRVSLY_GENERATED)
PRVSLY_KIT_TOKENS := $(PRVSLY_GENERATED)/prvsly_kit_tokens.hpp
PRVSLY_KIT_EDGES := $(PRVSLY_GENERATED)/prvsly_kit_edges.hpp
PRVSLY_KIT_PICTURES := $(PRVSLY_GENERATED)/prvsly_kit_pictures.hpp
PRVSLY_KIT_FACES := $(PRVSLY_GENERATED)/prvsly_kit_faces.hpp
# The numbers the admin's lamps are drawn by (kit_meters.py), out of the
# kit's script and the Activity window's, so the Control Board's rows and chart of
# lamps light by the same rules.
PRVSLY_KIT_METERS := $(PRVSLY_GENERATED)/prvsly_kit_meters.hpp
PRVSLY_F12_LAYOUT := $(PRVSLY_GENERATED)/prvsly_f12_layout.hpp
# The parts of NeXTSTEP's screen the kernel looks for (screen_parts.py), out
# of the tests' screens.json and its recordings: the title of the Power panel,
# which the kernel answers when it asked for it, and the Workspace menu's
# title bar, by which the admin's state says what NeXTSTEP shows.
PRVSLY_SCREEN_PARTS := $(PRVSLY_GENERATED)/prvsly_screen_parts.hpp
PRVSLY_DIMENSION_ROM := $(PRVSLY_GENERATED)/prvsly_dimension_rom.hpp
PRVSLY_BOOT_PHOTOS := $(PRVSLY_GENERATED)/prvsly_boot_photos.hpp
PRVSLY_WORLD_MAP := $(PRVSLY_GENERATED)/prvsly_world_map.hpp
PRVSLY_KIT_HEADERS := $(PRVSLY_KIT_TOKENS) $(PRVSLY_KIT_EDGES) $(PRVSLY_KIT_PICTURES) $(PRVSLY_KIT_FACES) $(PRVSLY_KIT_METERS) $(PRVSLY_F12_LAYOUT) \
                      $(PRVSLY_SCREEN_PARTS) $(PRVSLY_DIMENSION_ROM) $(PRVSLY_BOOT_PHOTOS) $(PRVSLY_WORLD_MAP)
# What each header is made from besides its own script: the files of the
# interface it reads, so a change to one makes the headers again.
PRVSLY_KIT_INPUTS := scripts/build/interface_kit.py $(shell find previously-admin/web -type f)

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

$(PRVSLY_KIT_METERS): scripts/build/kit_meters.py scripts/build/kit_tokens.py scripts/build/interface_kit.py \
                      previously-admin/interface/nextstep.js previously-admin/interface/app/activity.js
	@echo "  GEN   $@"
	@python3 $< $@

$(PRVSLY_F12_LAYOUT): scripts/build/f12_layout.py scripts/build/kit_tokens.py docs/f12-mockup/layout.json
	@echo "  GEN   $@"
	@python3 $< docs/f12-mockup/layout.json $@

$(PRVSLY_SCREEN_PARTS): scripts/build/screen_parts.py scripts/build/kit_tokens.py tests/pi/screens.py tests/pi/screens.json \
                        $(wildcard tests/pi/recordings/*.ppm.gz)
	@echo "  GEN   $@"
	@python3 $< $@

$(PRVSLY_DIMENSION_ROM): scripts/build/dimension_rom.py scripts/build/admin_files.py scripts/build/kit_tokens.py card/roms/ND_step1_v43.BIN
	@echo "  GEN   $@"
	@python3 $< $@

$(PRVSLY_BOOT_PHOTOS): scripts/build/boot_photos.py scripts/build/kit_pictures.py scripts/build/kit_tokens.py \
                       $(wildcard interface/boot/photos/*.png)
	@echo "  GEN   $@"
	@python3 $< $@

$(PRVSLY_WORLD_MAP): scripts/build/world_map.py scripts/build/kit_pictures.py scripts/build/kit_tokens.py \
                     interface/f12/map/world-map.png interface/f12/map/zones.json
	@echo "  GEN   $@"
	@python3 $< $@
