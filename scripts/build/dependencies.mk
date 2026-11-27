#
# Dependency files: each compilation writes one beside its object, naming
# every header the object was built from, so a changed header builds again
# the objects that include it and no others. The kernel's own objects
# (scripts/build/kernel.mk) and Previous's, SLiRP's, zlib's and the patched
# copies' (scripts/build/previous_library.mk), for a Pi and for the desktop,
# are compiled with
#
#   PRVSLY_DEPENDENCY_FLAGS   the compiler's flags that write $(@:.o=.d).tmp
#   PRVSLY_KEEP_DEPENDENCIES  the command that makes it $(@:.o=.d), with the
#                             object's time, run once the compilation has
#                             succeeded
#
# and the build that compiles them includes the dependency files that exist.
# Each object depends on its dependency file (scripts/build/kernel.mk), which
# the compile writes after the object. macOS's make, GNU Make 3.81, compares
# whole seconds, so a dependency file written in the next second would make
# its object out of date, and make -q in scripts/build/release_inputs.py would
# refuse the kernel just built. The dependency file therefore takes its
# object's time.
# -MD keeps the headers given with -isystem, which the emulator still
# depends on; -MP lets a removed header be replaced in the source before
# rebuilding. CHECK_DEPS, Circle's switch (its Rules.mk), is 1 by default;
# 0 leaves both empty, and no dependency file is written.
#

CHECK_DEPS ?= 1
ifeq ($(strip $(CHECK_DEPS)),1)
PRVSLY_DEPENDENCY_FLAGS = -MD -MP -MT $@ -MF $(@:.o=.d).tmp
PRVSLY_KEEP_DEPENDENCIES = mv -f $(@:.o=.d).tmp $(@:.o=.d) && touch -r $@ $(@:.o=.d)
endif
