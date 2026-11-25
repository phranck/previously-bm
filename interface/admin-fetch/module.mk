# interface/admin-fetch: The https addresses the admin may fetch, the hosts and IPv4 addresses a fetch may reach, and the HTTP response read as it arrives.

MODULES += interface/admin-fetch
interface/admin-fetch.interface := interface/admin-fetch/web_address.hpp interface/admin-fetch/allowed_hosts.hpp interface/admin-fetch/response_reader.hpp
interface/admin-fetch.sources := interface/admin-fetch/web_address.cpp interface/admin-fetch/allowed_hosts.cpp interface/admin-fetch/response_reader.cpp
interface/admin-fetch.depends := core/numbers core/text interface/admin-http
interface/admin-fetch.test_depends := core/testing
interface/admin-fetch.tests := interface/admin-fetch/web_address_test interface/admin-fetch/allowed_hosts_test interface/admin-fetch/response_reader_test
interface/admin-fetch/web_address_test.sources := interface/admin-fetch/web_address_test.cpp interface/admin-fetch/web_address.cpp
interface/admin-fetch/allowed_hosts_test.sources := interface/admin-fetch/allowed_hosts_test.cpp interface/admin-fetch/allowed_hosts.cpp
interface/admin-fetch/response_reader_test.sources := interface/admin-fetch/response_reader_test.cpp interface/admin-fetch/response_reader.cpp core/text/any_case.cpp
