#
# A copy of files of another project with Previously's patches applied, made
# at build time, so the files in third_party/ stay as they were fetched
# (patches/README.md): Previous's (scripts/build/previous_patches.mk) and
# MAME's i860 decoder (scripts/build/mame_i860.mk).
#
# A copy is made again when a file it copies or a patch it applies changes,
# and when a patch or a file joins its set or leaves it. Taking a patch away
# leaves nothing whose time make could compare, so a stamp beside each copy's
# folder holds the names of its files and its patches and is rewritten only
# when they change (scripts/build/stamp.mk). The stamp is not inside the
# folder, because making the copy empties the folder.
#

include scripts/build/stamp.mk

# $(call prvsly_copy_inputs,FOLDER,ROOT,FILES,PATCHES): what the copy in
# FOLDER of FILES of ROOT with PATCHES applied is made from: the files, the
# patches, and the stamp FOLDER.patches, which this writes when FILES or
# PATCHES name others than it holds.
prvsly_copy_inputs = $(addprefix $(2)/,$(3)) $(4) \
        $(call prvsly_write_if_changed,$(1).patches,$(3) $(4))$(1).patches

# $(call prvsly_copy_and_patch,FOLDER,ROOT,FILES,PATCHES): the recipe that
# makes the copy. FOLDER is emptied, FILES of ROOT are copied to the same
# paths in FOLDER, and PATCHES, whose paths are relative to ROOT, are applied
# there in their order. A patch that does not apply stops the build.
prvsly_copy_and_patch = rm -rf $(1) && mkdir -p $(1) && \
        for file in $(3); do mkdir -p $(1)/$$(dirname $$file) && cp $(2)/$$file $(1)/$$file || exit 1; done && \
        for patch in $(4); do echo "  PATCH $$patch"; patch -s -p1 -d $(1) < $$patch || exit 1; done
