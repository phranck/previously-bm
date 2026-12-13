# interface/admin-test: The routes only a test build of the admin has: the screen, keys, the mouse, the test card, the log, removal of the Wi-Fi file, of a downloaded CD image, of a fetched system's disk and of a copy of a disk, the SHA-1 of a fetched system's disk, a test disk made under a system's name, the firmware settings read and replaced, the files of a card's first start read, replaced and removed, and a profile started, stopped and handed over.

MODULES += interface/admin-test
interface/admin-test.interface := interface/admin-test/system_digest.hpp interface/admin-test/system_removal.hpp interface/admin-test/test_disk.hpp interface/admin-test/test_machine.hpp interface/admin-test/test_routes.hpp
interface/admin-test.sources := interface/admin-test/system_digest.cpp interface/admin-test/system_removal.cpp interface/admin-test/test_disk.cpp interface/admin-test/test_routes.cpp
interface/admin-test.depends := core/memory core/next core/numbers core/profiler core/settings core/text interface/admin-crypto interface/admin-disks interface/admin-frame interface/admin-http interface/admin-kernel interface/admin-software interface/test-api
interface/admin-test.test_api := 1
interface/admin-test.test_depends := core/testing
interface/admin-test.tests := interface/admin-test/system_digest_test interface/admin-test/system_removal_test interface/admin-test/test_disk_test interface/admin-test/test_routes_test
# The routes alone and through the frame and its connections, with what the frame stands on, and the check of a new `config.txt`.
interface/admin-test/test_routes_test.sources = interface/admin-test/test_routes_test.cpp interface/admin-test/test_routes.cpp interface/admin-disks/known_systems.cpp interface/admin-kernel/kernel_place.cpp core/profiler/recording_bytes.cpp core/profiler/recording.cpp interface/admin-http/query_number.cpp interface/admin-http/query.cpp core/testing/allocation_failure.cpp $(interface/admin-frame/stack_sources)
# The digest over a card in memory, with what the card's layout and SHA-1 stand on.
interface/admin-test/system_digest_test.sources = interface/admin-test/system_digest_test.cpp interface/admin-test/system_digest.cpp core/testing/allocation_failure.cpp interface/admin-crypto/sha1.cpp interface/admin-disks/known_systems.cpp interface/admin-disks/card_name.cpp interface/admin-disks/card_layout.cpp $(interface/admin-disks/test_support_sources)
# The removal over a card in memory, with what the card's layout stands on.
interface/admin-test/system_removal_test.sources = interface/admin-test/system_removal_test.cpp interface/admin-test/system_removal.cpp interface/admin-disks/known_systems.cpp interface/admin-disks/card_name.cpp interface/admin-disks/card_layout.cpp $(interface/admin-disks/test_support_sources)
# The test disk over a card in memory, with what the card's layout stands on.
interface/admin-test/test_disk_test.sources = interface/admin-test/test_disk_test.cpp interface/admin-test/test_disk.cpp interface/admin-disks/known_systems.cpp interface/admin-disks/card_name.cpp interface/admin-disks/card_layout.cpp $(interface/admin-disks/test_support_sources)
