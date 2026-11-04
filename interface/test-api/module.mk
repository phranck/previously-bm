# interface/test-api: The test builds' web endpoints: a screenshot of the screen, keys, the mouse and a test card in place of the NeXT's picture.

MODULES += interface/test-api
interface/test-api.interface := interface/test-api/test_card.hpp interface/test-api/test_reply.hpp interface/test-api/testapi.hpp
interface/test-api.sources := interface/test-api/test_card.cpp interface/test-api/testapi.cpp
interface/test-api.depends := core/concurrency core/input core/memory core/picture core/screenshot interface/admin-http
interface/test-api.test_api := 1
interface/test-api.test_depends := core/testing
interface/test-api.tests := interface/test-api/test_card_test
interface/test-api/test_card_test.sources := interface/test-api/test_card_test.cpp interface/test-api/test_card.cpp
