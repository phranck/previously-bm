# interface/admin-fetch: The https addresses the admin may fetch, the hosts and IPv4 addresses a fetch may reach, archive.org's hosts, the HTTP response read as it arrives, and the HTTPS client that fetches from allowed hosts only.

MODULES += interface/admin-fetch
interface/admin-fetch.interface := interface/admin-fetch/web_address.hpp interface/admin-fetch/allowed_hosts.hpp interface/admin-fetch/archive_hosts.hpp interface/admin-fetch/response_reader.hpp interface/admin-fetch/fetch.hpp interface/admin-fetch/kept_body.hpp interface/admin-fetch/memory_transport.hpp interface/admin-fetch/no_transport.hpp
interface/admin-fetch.sources := interface/admin-fetch/web_address.cpp interface/admin-fetch/allowed_hosts.cpp interface/admin-fetch/response_reader.cpp interface/admin-fetch/fetch.cpp
interface/admin-fetch.depends := core/numbers core/text interface/admin-http
interface/admin-fetch.test_depends := core/testing
interface/admin-fetch.tests := interface/admin-fetch/web_address_test interface/admin-fetch/allowed_hosts_test interface/admin-fetch/archive_hosts_test interface/admin-fetch/response_reader_test interface/admin-fetch/fetch_test
interface/admin-fetch/web_address_test.sources := interface/admin-fetch/web_address_test.cpp interface/admin-fetch/web_address.cpp
interface/admin-fetch/allowed_hosts_test.sources := interface/admin-fetch/allowed_hosts_test.cpp interface/admin-fetch/allowed_hosts.cpp
interface/admin-fetch/response_reader_test.sources := interface/admin-fetch/response_reader_test.cpp interface/admin-fetch/response_reader.cpp core/text/any_case.cpp
interface/admin-fetch/fetch_test.sources := interface/admin-fetch/fetch_test.cpp interface/admin-fetch/fetch.cpp interface/admin-fetch/response_reader.cpp interface/admin-fetch/web_address.cpp interface/admin-fetch/allowed_hosts.cpp core/text/any_case.cpp
interface/admin-fetch/archive_hosts_test.sources := interface/admin-fetch/archive_hosts_test.cpp interface/admin-fetch/allowed_hosts.cpp
