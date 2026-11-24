#
# Checks every module's dependencies (scripts/gates/depends.py), builds
# and runs the host tests every module names in its module.mk, each with the
# bar's flags and sanitizers (scripts/gates/bar.mk) and the tree's root on
# the include path, then the tests of the test loops and of the gate.
#
#   make -f scripts/build/host_tests.mk [test] [COVERAGE=1]
#
# Run from the tree's root, where module.mk files name their paths from.
# A module.mk says, for each test it lists, which sources it is built from
# (<test>.sources), where it needs others, which sanitizers
# (<test>.sanitizers, "thread" for ThreadSanitizer), and what else its
# compiler is given (<test>.flags), such as the folders of a vendored
# project's headers.
#
# COVERAGE=1 builds them instrumented for clang's source-based coverage
# into build/host-coverage/, for scripts/gates/coverage.py, which asks
# for the programs (print-programs) and the modules' and tests' sources
# (print-sources).
#

include scripts/gates/bar.mk

COVERAGE ?= 0
ifeq ($(COVERAGE),1)
OUT := build/host-coverage
else
OUT := build/host
endif
CXX ?= c++
# The root for the project's own includes, with -iquote, so only quoted
# includes look there.
CXXFLAGS := -O1 -g $(PRVSLY_CXX_STANDARD) $(PRVSLY_BAR_WARNINGS) -iquote .
# ThreadSanitizer needs optimization to run its tests in time, and threads.
THREAD_SANITIZER_FLAGS := -O2 -fsanitize=thread -pthread
# PRVSLY_COVERAGE tells a test that stops a child process on purpose to
# write the child's profile first (core/memory/span_at_test.cpp).
ifeq ($(COVERAGE),1)
CXXFLAGS += -fprofile-instr-generate -fcoverage-mapping -DPRVSLY_COVERAGE
endif
HOST_TESTS := 1
# The linker's flag that leaves out every section nothing reaches, for a
# test that links one of Previous's files without all that file calls.
PRVSLY_DEAD_STRIP := -Wl,--gc-sections
ifeq ($(shell uname),Darwin)
PRVSLY_DEAD_STRIP := -Wl,-dead_strip
endif

# Previous's flags and its patches, for the tests that build one of its
# files as the build does; the module.mk files read them as they are
# included.
include scripts/build/previous_flags.mk
include scripts/build/previous_patches.mk
include scripts/build/modules.mk
# The kit's headers, which interface/nextstep/'s tests include.
include scripts/build/kit.mk
CXXFLAGS += $(PRVSLY_GENERATED_INCLUDE)

TESTS := $(foreach module,$(MODULES),$($(module).tests))
PROGRAMS := $(addprefix $(OUT)/,$(TESTS)) $(addprefix $(OUT)/,$(CUSTOM_TESTS))
# A test is built again when any header of a module changes: one call
# compiles and links all of a test's sources, which leaves no reliable
# per-source dependency file, and rebuilding every test is cheap.
HEADERS := $(foreach module,$(MODULES),$(wildcard $(module)/*.hpp $(module)/*.h)) $(PRVSLY_KIT_HEADERS)

# The sanitizer flags TEST asks for: AddressSanitizer and
# UndefinedBehaviorSanitizer unless it names others.
sanitizers = $(if $(filter thread,$($(1).sanitizers)),$(THREAD_SANITIZER_FLAGS),$(PRVSLY_SANITIZER_FLAGS))

define test_rule
$(OUT)/$(1): $($(1).sources) $$(HEADERS)
	@mkdir -p $$(dir $$@)
	$$(CXX) $$(CXXFLAGS) $(call sanitizers,$(1)) $($(1).flags) -o $$@ $($(1).sources)
endef
$(foreach test,$(TESTS),$(eval $(call test_rule,$(test))))

# The standalone core's implementation includes this decoder directly.
$(OUT)/emulator/dimension/i860_test: third_party/mame-i860/i860dec.hxx

.PHONY: all test print-programs print-sources
all: $(PROGRAMS)

# The gate, every program, then the Python tests; the first failure stops
# it.
test: $(PROGRAMS)
	@python3 scripts/gates/depends.py
	@for program in $(PROGRAMS); do "$$program" || exit 1; done
	@python3 tests/pi/testloop_test.py
	@python3 tests/pi/pilock_test.py
	@python3 tests/pi/dialogwatch_test.py
	@python3 tests/pi/events_test.py
	@python3 tests/pi/reboot_response_test.py
	@python3 tests/pi/screens_test.py
	@python3 tests/pi/checks_test.py
	@python3 tests/pi/profiler_recording_test.py
	@python3 tests/pi/profiler_symbols_test.py
	@python3 tests/pi/profiler_stacks_test.py
	@python3 tests/pi/perfetto_trace_test.py
	@python3 tests/pi/profiler_trace_test.py
	@python3 tests/pi/profiler_steps_test.py
	@python3 tests/pi/profiler_summary_test.py
	@python3 tests/pi/profiler_test.py
	@python3 tests/pi/nextagent_test.py
	@python3 tests/desktop/run_test.py
	@python3 scripts/gates/depends_test.py
	@python3 scripts/gates/evidence_test.py
	@python3 scripts/gates/circle_options_test.py
	@python3 scripts/gates/scheduler_callers_test.py
	@python3 scripts/gates/undocumented_values_test.py
	@python3 tests/circle/irq_stub_test.py
	@python3 tests/circle/red_run_test.py
	@python3 scripts/build/pinned_test.py
	@python3 scripts/build/fetch_firmware_test.py
	@python3 scripts/build/fetch_previous_test.py
	@python3 scripts/build/docs_logo_test.py
	@python3 scripts/build/docs_icons_test.py
	@python3 scripts/build/docs_fonts_test.py
	@python3 scripts/build/docs_test.py
	@python3 scripts/build/docs_html_test.py
	@python3 scripts/build/previous_sources_test.py
	@python3 scripts/build/previous_patches_test.py
	@python3 scripts/build/kit_tokens_test.py
	@python3 scripts/build/screen_parts_test.py
	@python3 scripts/build/kit_edges_test.py
	@python3 scripts/build/kit_pictures_test.py
	@python3 scripts/build/boot_photos_test.py
	@python3 scripts/build/svg_pictures_test.py
	@python3 scripts/build/kit_faces_test.py
	@python3 scripts/build/admin_files_test.py
	@python3 scripts/build/dimension_rom_test.py
	@python3 scripts/build/version_test.py
	@python3 scripts/build/release_inputs_test.py
	@python3 scripts/build/check_card_test.py

# The test programs, for scripts/gates/coverage.py.
print-programs:
	@echo $(PROGRAMS)

# Each module's sources, then each test's, one a line: "module NAME
# SOURCES..." and "test NAME SOURCES...", for scripts/gates/coverage.py.
print-sources:
	@$(foreach module,$(MODULES),echo "module $(module) $($(module).sources)";)
	@$(foreach test,$(TESTS),echo "test $(test) $($(test).sources)";)
