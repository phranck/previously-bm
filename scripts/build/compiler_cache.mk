# Optional ccache for single-source compilation. An empty PRVSLY_CCACHE
# disables it; another value names the executable. Detect it once, without
# fetching or installing anything. Links and multi-source generators are
# left to their compiler directly.
ifeq ($(origin PRVSLY_CCACHE),undefined)
PRVSLY_CCACHE := $(shell command -v ccache 2>/dev/null)
endif

prvsly_compile = $(if $(strip $(PRVSLY_CCACHE)),$(PRVSLY_CCACHE) )$(1)
