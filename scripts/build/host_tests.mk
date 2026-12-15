#
# Checks every module's dependencies (scripts/gates/depends.py), builds
# and runs the host tests every module names in its module.mk, each with the
# bar's flags and sanitizers (scripts/gates/bar.mk) and the tree's root on
# the include path, then the tests of the test loops and of the gate.
#
#   make -f scripts/build/host_tests.mk -jN [test] [COVERAGE=1]
#
# Run from the tree's root, where module.mk files name their paths from.
# Each test builds and runs as a target of its own, so -jN builds and runs
# N at once; the Makefile's make test gives it one job per core
# (scripts/build/jobs.mk).
# A module.mk says, for each test it lists, which sources it is built from
# (<test>.sources), where it needs others, which sanitizers
# (<test>.sanitizers, "thread" for ThreadSanitizer), and what else its
# compiler is given (<test>.flags), such as the folders of a vendored
# project's headers, and which vendored C sources it links
# (<test>.c_sources), each compiled once into $(OUT)/ with the C compiler.
# A test that links Openwall's yescrypt names YESCRYPT_TEST_OBJECTS among its
# sources.
#
# COVERAGE=1 builds them instrumented for clang's source-based coverage
# into build/host-coverage/, for scripts/gates/coverage.py, which asks
# for the programs (print-programs) and the modules' and tests' sources
# (print-sources), and runs the programs (run-programs).
#

include scripts/gates/bar.mk

COVERAGE ?= 0
ifeq ($(COVERAGE),1)
OUT := build/host-coverage
else
OUT := build/host
endif
CXX ?= c++
CC ?= cc
# The root for the project's own includes, with -iquote, so only quoted
# includes look there.
CXXFLAGS := -O1 -g $(PRVSLY_CXX_STANDARD) $(PRVSLY_BAR_WARNINGS) -iquote .
# ThreadSanitizer needs optimization to run its tests in time, and threads.
THREAD_SANITIZER_FLAGS := -O2 -fsanitize=thread -pthread
# PRVSLY_COVERAGE tells a test that stops a child process on purpose to
# write the child's profile first (core/memory/span_at_test.cpp).
# A test's program is linked with LDFLAGS; the coverage build's needs the
# profile's runtime.
LDFLAGS := -g
ifeq ($(COVERAGE),1)
CXXFLAGS += -fprofile-instr-generate -fcoverage-mapping -DPRVSLY_COVERAGE
LDFLAGS += -fprofile-instr-generate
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
MAME_I860_PATCHED_DIR := $(OUT)/mame-i860-patched
include scripts/build/mame_i860.mk
include scripts/build/lzma_sdk.mk
YESCRYPT_PATCHED_DIR := $(OUT)/yescrypt-patched
include scripts/build/yescrypt.mk
YESCRYPT_TEST_OBJECTS := $(addprefix $(OUT)/yescrypt/,$(YESCRYPT_SRCS:.c=.o))
include scripts/build/mbedtls.mk
include scripts/build/modules.mk
include scripts/build/compiler_cache.mk
# The kit's headers, which interface/nextstep/'s tests include.
include scripts/build/kit.mk
CXXFLAGS += $(PRVSLY_GENERATED_INCLUDE)

TESTS := $(foreach module,$(MODULES),$($(module).tests))
PROGRAMS := $(addprefix $(OUT)/,$(TESTS)) $(addprefix $(OUT)/,$(CUSTOM_TESTS))
# Each source of a test compiles to an object of that test's own, through
# ccache where there is one (scripts/build/compiler_cache.mk), so a source
# compiled before with the same flags, for this test or another, comes from
# the cache. Each object also waits for every header of a module, so the
# kit's generated headers exist before the first compile, and is built
# again when one changes; its dependency file (-MMD) adds the other headers
# it includes, the stubs' and the vendored projects' quoted ones among them.
HEADERS := $(foreach module,$(MODULES),$(wildcard $(module)/*.hpp $(module)/*.h)) $(PRVSLY_KIT_HEADERS)
OBJECTS := $(OUT)/objects
DEPENDENCY_FLAGS := -MMD -MP

# The sanitizer flags TEST asks for: AddressSanitizer and
# UndefinedBehaviorSanitizer unless it names others.
sanitizers = $(if $(filter thread,$($(1).sanitizers)),$(THREAD_SANITIZER_FLAGS),$(PRVSLY_SANITIZER_FLAGS))

# The objects of the vendored C sources TEST links (<test>.c_sources).
c_objects = $(addprefix $(OUT)/,$($(1).c_sources:.c=.o))

# The objects TEST compiles from its C++ sources, and the objects it names
# among its sources, which rules of their own make.
test_objects = $(patsubst %.cpp,$(OBJECTS)/$(1)/%.o,$(filter %.cpp,$($(1).sources)))
named_objects = $(filter-out %.cpp,$($(1).sources))

# A test's flags (<test>.flags) that only its link reads, and those its
# compiles read.
link_flag_patterns := -l% -L% -Wl,%
link_flags = $(filter $(link_flag_patterns),$($(1).flags))
compile_flags = $(filter-out $(link_flag_patterns),$($(1).flags))

define test_rule
$(call test_objects,$(1)): $(OBJECTS)/$(1)/%.o: %.cpp $$(HEADERS)
	@mkdir -p $$(dir $$@)
	@echo "  CXX   $$@"
	@$$(call prvsly_compile,$$(CXX)) $$(CXXFLAGS) $(call sanitizers,$(1)) $(call compile_flags,$(1)) $$(DEPENDENCY_FLAGS) -c -o $$@ $$<

$(OUT)/$(1): $(call test_objects,$(1)) $(call named_objects,$(1)) $(call c_objects,$(1))
	@mkdir -p $$(dir $$@)
	@echo "  LD    $$@"
	@$$(CXX) $$(LDFLAGS) $(call sanitizers,$(1)) -o $$@ $(call test_objects,$(1)) $(call named_objects,$(1)) \
		$(call c_objects,$(1)) $(call link_flags,$(1))
endef
$(foreach test,$(TESTS),$(eval $(call test_rule,$(test))))
# The objects' dependency files, from their last compile.
-include $(shell find $(OBJECTS) -name '*.d' 2>/dev/null)

# A vendored C source, kept as its project has it, so compiled without the
# bar's warnings (LZMA_SDK_CFLAGS, scripts/build/lzma_sdk.mk) and with the
# sanitizers every test has unless it names others. VENDORED_CFLAGS adds what
# a project's sources need, for mbed TLS its headers and configuration.
$(OUT)/third_party/%.o: third_party/%.c
	@mkdir -p $(dir $@)
	@echo "  CC    $@"
	@$(CC) -O1 -g $(LZMA_SDK_CFLAGS) $(VENDORED_CFLAGS) $(PRVSLY_SANITIZER_FLAGS) -c -o $@ $<
$(OUT)/third_party/circle-stdlib/libs/mbedtls/%.o: VENDORED_CFLAGS = $(PRVSLY_MBEDTLS_VERIFY_FLAGS)

# The threading options change the layout of mbed TLS contexts.
$(call c_objects,boards/raspberry-pi/https/release_signature_check_test): boards/raspberry-pi/https/host/prvsly_mbedtls_verify_config.h

# Openwall's yescrypt, each source from this build's copy where
# patches/yescrypt/ changes it (prvsly_yescrypt_source,
# scripts/build/yescrypt.mk), compiled as the vendored sources above are.
$(YESCRYPT_TEST_OBJECTS): $(OUT)/yescrypt/%.o: $(YESCRYPT_INPUTS)
	@mkdir -p $(dir $@)
	@echo "  CC    $@"
	@$(CC) -O1 -g $(YESCRYPT_CFLAGS) $(PRVSLY_SANITIZER_FLAGS) -c -o $@ $(call prvsly_yescrypt_source,$*.c)
# The check over it includes yescrypt's header as a system's, in whichever
# test links it (interface/admin-crypto/yescrypt.cpp).
$(OBJECTS)/%/interface/admin-crypto/yescrypt.o: CXXFLAGS += $(YESCRYPT_INCLUDE)

# The standalone core builds MAME's decoder in, from this build's patched
# copy (scripts/build/mame_i860.mk), which its test's module.mk gives the
# compiler.
$(OBJECTS)/emulator/dimension/i860_test/emulator/dimension/i860.o: $(MAME_I860_STAMP)

# The tests of the test loops, the gates and the build, and the host tests of
# Circle's own unittest/ that the integration carries (CIRCLE_UNITTESTS in
# tests/circle/module.mk), each a Python script run from the tree's root.
PYTHON_TESTS := tests/pi/cockpit_previews_test.py tests/pi/testloop_test.py tests/pi/pilock_test.py tests/pi/dialogwatch_test.py tests/pi/events_test.py tests/pi/display_plug_test.py \
	tests/pi/reboot_response_test.py tests/pi/screens_test.py tests/pi/checks_test.py tests/pi/first_start_test.py tests/pi/first_start_password_test.py tests/pi/profiler_recording_test.py \
	tests/pi/profiler_symbols_test.py tests/pi/profiler_stacks_test.py tests/pi/perfetto_trace_test.py \
	tests/pi/profiler_trace_test.py tests/pi/profiler_steps_test.py tests/pi/profiler_summary_test.py tests/pi/profiler_test.py \
	tests/pi/nextagent_test.py tests/pi/terminal_client_test.py tests/pi/update_check_test.py tests/desktop/run_test.py tests/admin/client_test_test.py scripts/gates/depends_test.py scripts/gates/evidence_test.py \
	scripts/gates/circle_options_test.py scripts/gates/scheduler_callers_test.py scripts/gates/undocumented_values_test.py \
	tests/circle/irq_stub_test.py tests/circle/red_run_test.py scripts/build/pinned_test.py scripts/build/fetch_firmware_test.py \
	scripts/build/fetch_previous_test.py scripts/build/fetch_mame_i860_test.py scripts/build/docs_logo_test.py scripts/build/docs_icons_test.py \
	scripts/build/docs_fonts_test.py scripts/build/docs_test.py scripts/build/docs_html_test.py \
	scripts/build/previous_sources_test.py scripts/build/previous_patches_test.py scripts/build/kit_tokens_test.py \
	scripts/build/screen_parts_test.py scripts/build/kit_edges_test.py scripts/build/kit_pictures_test.py scripts/build/world_map_test.py \
	scripts/build/boot_photos_test.py scripts/build/boot_trial_test.py scripts/build/svg_pictures_test.py scripts/build/kit_faces_test.py scripts/build/kit_meters_test.py \
	scripts/build/admin_files_test.py scripts/build/dimension_rom_test.py scripts/build/version_test.py \
	scripts/build/release_inputs_test.py scripts/build/check_card_test.py scripts/build/release_test.py scripts/build/card_image_test.py scripts/build/card_mirror_test.py scripts/build/secrets_file_test.py \
	scripts/build/imager_manifest_test.py scripts/build/known_systems_test.py \
	$(CIRCLE_UNITTESTS)

# One target a test, which runs it, so make runs as many at once as it has
# jobs, each program as soon as it is built. run/PROGRAM runs a program,
# python/SCRIPT a Python test. Each run writes what the test prints into
# $(LOGS)/, by the test's path below $(OUT)/ or the script's, and the
# recipe prints PASS and that name, or FAIL, the name and that output, so the output of tests that run at once never
# mixes. The targets are phony: each test runs every time.
LOGS := $(OUT)/logs
PROGRAM_RUNS := $(addprefix run/,$(PROGRAMS))
PYTHON_RUNS := $(addprefix python/,$(PYTHON_TESTS))

# $(call run_logged,NAME,COMMAND) runs COMMAND with its output in NAME's
# log, and reports it as the comment above says.
run_logged = mkdir -p $(dir $(LOGS)/$(1)) && \
	if $(2) > $(LOGS)/$(1).log 2>&1; then echo "  PASS  $(1)"; \
	else status=$$?; echo "  FAIL  $(1) (exit $$status)"; cat $(LOGS)/$(1).log; exit 1; fi

.PHONY: all test depends run-programs print-programs print-sources $(PROGRAM_RUNS) $(PYTHON_RUNS)
all: $(PROGRAMS)

$(PROGRAM_RUNS): run/%: %
	@$(call run_logged,$(patsubst $(OUT)/%,%,$*),"$*")

$(PYTHON_RUNS): python/%:
	@$(call run_logged,$*,python3 $*)

# The profiler's Python tests read the recording that core/profiler/recording_fixture_test writes, and each one
# builds that program with its own make (FIXTURE in tests/pi/profiler_recording_test.py names the same path). Under
# -jN they would link it at the same moment, so it is built here once, before any of them starts.
PROFILER_FIXTURE := $(OUT)/core/profiler/recording_fixture_test
PROFILER_FIXTURE_RUNS := $(addprefix python/tests/pi/,profiler_recording_test.py profiler_summary_test.py \
	profiler_test.py profiler_trace_test.py)
$(PROFILER_FIXTURE_RUNS): $(PROFILER_FIXTURE)

depends:
	@python3 scripts/gates/depends.py

# Every program, for scripts/gates/coverage.py, which gives them where to
# write their profiles.
run-programs: $(PROGRAM_RUNS)

# The gate, every program and the Python tests; the first failure stops it,
# once the tests already running have ended.
test: depends $(PROGRAM_RUNS) $(PYTHON_RUNS)

# The test programs, for scripts/gates/coverage.py.
print-programs:
	@echo $(PROGRAMS)

# Each module's sources, then each test's, one a line: "module NAME
# SOURCES..." and "test NAME SOURCES...", for scripts/gates/coverage.py.
print-sources:
	@$(foreach module,$(MODULES),echo "module $(module) $($(module).sources)";)
	@$(foreach test,$(TESTS),echo "test $(test) $($(test).sources)";)
