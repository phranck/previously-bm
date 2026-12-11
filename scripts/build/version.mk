#
# The version a build shows, for the kernels (scripts/build/kernel.mk) and
# the desktop simulator (scripts/build/desktop.mk): the product's name, its
# release, the Control Board's release and the commit (scripts/build/version.py)
# and Previous's revision, as the defines
# the sources that show them read. The test loop gives the commit on the
# command line, so that two builds of the same uncommitted changes can be
# told apart.
#

# Each is worked out once, as the makefiles are read: every compile's flags
# hold them, and "?=" would run version.py again for each.
ifeq ($(origin PRVSLY_VERSION),undefined)
PRVSLY_VERSION := $(shell python3 scripts/build/version.py --release)
endif
ifeq ($(origin PRVSLY_CONTROL_BOARD_VERSION),undefined)
PRVSLY_CONTROL_BOARD_VERSION := $(shell python3 scripts/build/version.py --control-board)
endif
ifeq ($(origin PRVSLY_PRODUCT),undefined)
PRVSLY_PRODUCT := $(shell python3 scripts/build/version.py --product)
endif
ifeq ($(origin PRVSLY_COMMIT),undefined)
PRVSLY_COMMIT := $(shell python3 scripts/build/version.py --commit)
endif
# "r1858": the Subversion revision of Previous in third_party/previous.
PRVSLY_PREVIOUS_REVISION := r$(shell python3 scripts/build/fetch_previous.py --pinned)

# A space, which make has no literal for.
PRVSLY_SPACE := $(subst ,, )
# The product's name with each space written as C's octal escape "\040",
# its backslash doubled for the shell, so the define stays one word wherever
# the flags are passed on, as the libraries' own makes take them.
PRVSLY_PRODUCT_C := $(subst $(PRVSLY_SPACE),\\040,$(PRVSLY_PRODUCT))

VERSION_DEFINES = -DPRVSLY_VERSION=\"$(PRVSLY_VERSION)\" -DPRVSLY_COMMIT=\"$(PRVSLY_COMMIT)\" \
                  -DPRVSLY_CONTROL_BOARD_VERSION=\"$(PRVSLY_CONTROL_BOARD_VERSION)\" -DPRVSLY_PRODUCT=\"$(PRVSLY_PRODUCT_C)\" \
                  -DPRVSLY_PREVIOUS_REVISION=\"$(PRVSLY_PREVIOUS_REVISION)\"
