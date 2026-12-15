# interface/admin-update: A new release of Previously from GitHub: the list of releases and what of it counts on this machine, the versions and which is newer, the signed list of digests, the notes the page shows, and the install that downloads this board's kernel, puts it in place where its digest and signature hold, and restarts into it; the choice to look for releases on its own, and the hourly lookup while it stands; with the routes /api/update, /api/updates, /api/updates/look and /api/update/notes.

MODULES += interface/admin-update
interface/admin-update.interface := interface/admin-update/boot_trial.hpp interface/admin-update/boot_update.hpp interface/admin-update/release_list.hpp interface/admin-update/release_notes.hpp interface/admin-update/release_signature.hpp interface/admin-update/release_sums.hpp interface/admin-update/release_update.hpp interface/admin-update/release_version.hpp interface/admin-update/update_choice.hpp interface/admin-update/update_routes.hpp
interface/admin-update.sources := interface/admin-update/boot_update.cpp interface/admin-update/release_list.cpp interface/admin-update/release_notes.cpp interface/admin-update/release_sums.cpp interface/admin-update/release_update.cpp interface/admin-update/release_version.cpp interface/admin-update/update_choice.cpp interface/admin-update/update_routes.cpp
interface/admin-update.depends := core/numbers core/text interface/admin-crypto interface/admin-disks interface/admin-fetch interface/admin-frame interface/admin-http interface/admin-json interface/admin-kernel
interface/admin-update.test_depends := core/testing
interface/admin-update.tests := interface/admin-update/release_version_test interface/admin-update/release_sums_test interface/admin-update/release_notes_test interface/admin-update/release_list_test interface/admin-update/release_update_test interface/admin-update/update_choice_test interface/admin-update/update_routes_test
interface/admin-update/release_version_test.sources := interface/admin-update/release_version_test.cpp interface/admin-update/release_version.cpp
interface/admin-update/release_sums_test.sources := interface/admin-update/release_sums_test.cpp interface/admin-update/release_sums.cpp core/text/hex_text.cpp
interface/admin-update/release_notes_test.sources := interface/admin-update/release_notes_test.cpp interface/admin-update/release_notes.cpp interface/admin-update/release_version.cpp
# The list, read with what reading JSON and checking an address stand on.
interface/admin-update/list_sources = interface/admin-update/release_list.cpp interface/admin-update/release_version.cpp interface/admin-fetch/web_address.cpp interface/admin-fetch/allowed_hosts.cpp interface/admin-json/json_reader.cpp core/text/utf8.cpp core/text/hex_text.cpp
interface/admin-update/release_list_test.sources := interface/admin-update/release_list_test.cpp $(interface/admin-update/list_sources)
# The lookup and the install, with the fetch, the kernel on its way and the record they stand on.
interface/admin-update/update_sources = interface/admin-update/boot_update.cpp interface/admin-kernel/kernel_place.cpp interface/admin-kernel/arm_boost.cpp interface/admin-update/release_update.cpp interface/admin-update/release_sums.cpp $(interface/admin-update/list_sources) interface/admin-fetch/fetch.cpp interface/admin-fetch/response_reader.cpp interface/admin-kernel/kernel_blocks.cpp interface/admin-disks/job_record.cpp interface/admin-disks/known_systems.cpp interface/admin-crypto/sha256.cpp interface/admin-json/json_writer.cpp core/text/any_case.cpp core/text/span_writer.cpp core/text/text_line.cpp
interface/admin-update/release_update_test.sources := interface/admin-update/release_update_test.cpp $(interface/admin-update/update_sources) core/next/next_folder.cpp core/next/next_images.cpp core/next/next_ufs.cpp
interface/admin-update/update_choice_test.sources := interface/admin-update/update_choice_test.cpp interface/admin-update/update_choice.cpp interface/admin-json/json_reader.cpp core/text/utf8.cpp core/text/hex_text.cpp
# The routes, with the notes, the lent bodies and the frame's stack the rig reads answers with.
interface/admin-update/update_routes_test.sources = interface/admin-update/update_routes_test.cpp interface/admin-update/update_routes.cpp interface/admin-update/update_choice.cpp interface/admin-update/release_notes.cpp interface/admin-frame/json_bodies.cpp interface/admin-http/query.cpp interface/admin-update/boot_update.cpp interface/admin-kernel/kernel_place.cpp interface/admin-kernel/arm_boost.cpp interface/admin-update/release_update.cpp interface/admin-update/release_sums.cpp interface/admin-update/release_list.cpp interface/admin-update/release_version.cpp interface/admin-fetch/web_address.cpp interface/admin-fetch/allowed_hosts.cpp interface/admin-fetch/fetch.cpp interface/admin-fetch/response_reader.cpp interface/admin-kernel/kernel_blocks.cpp interface/admin-disks/job_record.cpp interface/admin-disks/known_systems.cpp core/text/text_line.cpp $(interface/admin-frame/stack_sources)

# Use the release writer's real USTAR headers, with no network or private keys.
ifdef HOST_TESTS
BOOT_FIXTURE := $(OUT)/interface/admin-update/boot-fixture.tar
$(BOOT_FIXTURE): scripts/build/boot_fixture.py scripts/build/boot_archive.py scripts/build/check_card.py scripts/build/fetch_firmware.py scripts/build/firmware.json card/config.txt
	@mkdir -p $(dir $@)
	@python3 scripts/build/boot_fixture.py > $@.new && mv $@.new $@
$(OUT)/interface/admin-update/release_update_test: $(BOOT_FIXTURE)
interface/admin-update/release_update_test.flags := -DPRVSLY_BOOT_FIXTURE='"$(BOOT_FIXTURE)"'
endif
