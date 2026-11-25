# interface/admin-test: The routes only a test build of the admin has: the screen, keys, the mouse, the test card, the log, removal of the Wi-Fi file and of a downloaded CD image, the firmware settings read and replaced, and a profile started, stopped and handed over.

MODULES += interface/admin-test
interface/admin-test.interface := interface/admin-test/test_machine.hpp interface/admin-test/test_routes.hpp
interface/admin-test.sources := interface/admin-test/test_routes.cpp
interface/admin-test.depends := core/numbers core/profiler interface/admin-frame interface/admin-http interface/admin-kernel interface/admin-software interface/test-api
interface/admin-test.test_api := 1
interface/admin-test.test_depends := core/testing
interface/admin-test.tests := interface/admin-test/test_routes_test
# The routes alone and through the frame and its connections, with what the frame stands on, and the check of a new `config.txt`.
interface/admin-test/test_routes_test.sources = interface/admin-test/test_routes_test.cpp interface/admin-test/test_routes.cpp interface/admin-kernel/kernel_place.cpp core/profiler/recording_bytes.cpp core/profiler/recording.cpp interface/admin-http/query_number.cpp interface/admin-http/query.cpp core/testing/allocation_failure.cpp $(interface/admin-frame/stack_sources)
