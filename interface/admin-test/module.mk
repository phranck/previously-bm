# interface/admin-test: The routes only a test build of the admin has: the screen, keys, the mouse, the test card and the log.

MODULES += interface/admin-test
interface/admin-test.interface := interface/admin-test/test_machine.hpp interface/admin-test/test_routes.hpp
interface/admin-test.sources := interface/admin-test/test_routes.cpp
interface/admin-test.depends := interface/admin-frame interface/admin-http interface/test-api
interface/admin-test.test_api := 1
interface/admin-test.test_depends := core/testing
interface/admin-test.tests := interface/admin-test/test_routes_test
# The routes alone and through the frame and its connections, with what the frame stands on.
interface/admin-test/test_routes_test.sources = interface/admin-test/test_routes_test.cpp interface/admin-test/test_routes.cpp interface/admin-http/query_number.cpp interface/admin-http/query.cpp $(interface/admin-frame/stack_sources)
