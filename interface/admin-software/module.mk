# interface/admin-software: The software catalog, its rules and its file of changes, the covers kept for it, the archive's hosts, and the routes that list and change it through a store.

MODULES += interface/admin-software
interface/admin-software.interface := interface/admin-software/archive_hosts.hpp interface/admin-software/software_catalog.hpp interface/admin-software/software_covers.hpp interface/admin-software/software_reasons.hpp interface/admin-software/software_store.hpp interface/admin-software/memory_software_store.hpp interface/admin-software/software_routes.hpp
interface/admin-software.sources := interface/admin-software/software_catalog.cpp interface/admin-software/software_covers.cpp interface/admin-software/software_routes.cpp
interface/admin-software.depends := core/memory core/text interface/admin-crypto interface/admin-disks interface/admin-fetch interface/admin-frame interface/admin-http interface/admin-json
interface/admin-software.test_depends := core/testing
interface/admin-software.tests := interface/admin-software/archive_hosts_test interface/admin-software/software_catalog_test interface/admin-software/software_routes_test
interface/admin-software/archive_hosts_test.sources := interface/admin-software/archive_hosts_test.cpp interface/admin-fetch/allowed_hosts.cpp
interface/admin-software/catalog_sources = interface/admin-software/software_catalog.cpp interface/admin-software/software_covers.cpp interface/admin-fetch/web_address.cpp interface/admin-fetch/allowed_hosts.cpp interface/admin-disks/known_systems.cpp interface/admin-crypto/sha256.cpp interface/admin-json/json_reader.cpp interface/admin-json/json_writer.cpp core/text/span_writer.cpp core/text/hex_text.cpp core/text/utf8.cpp
interface/admin-software/software_catalog_test.sources := interface/admin-software/software_catalog_test.cpp $(interface/admin-software/catalog_sources)
interface/admin-software/software_routes_test.sources := interface/admin-software/software_routes_test.cpp interface/admin-software/software_routes.cpp $(interface/admin-software/catalog_sources) interface/admin-frame/answer.cpp interface/admin-http/request_head.cpp interface/admin-http/response_head.cpp interface/admin-http/server_events.cpp interface/admin-http/query.cpp core/text/any_case.cpp
