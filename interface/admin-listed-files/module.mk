# interface/admin-listed-files: The files on the card an owner downloads from the admin and uploads to it, from a fixed list that holds neither the password file nor a kernel, and the routes that send and replace them over a store each board gives.

MODULES += interface/admin-listed-files
interface/admin-listed-files.interface := interface/admin-listed-files/dimension_rom_routes.hpp interface/admin-listed-files/listed_file_routes.hpp interface/admin-listed-files/listed_file_store.hpp interface/admin-listed-files/listed_files.hpp interface/admin-listed-files/memory_listed_file_store.hpp
interface/admin-listed-files.sources := interface/admin-listed-files/dimension_rom_routes.cpp interface/admin-listed-files/listed_file_routes.cpp interface/admin-listed-files/listed_files.cpp
interface/admin-listed-files.depends := core/next core/settings interface/admin-frame interface/admin-http interface/admin-json interface/admin-machine
interface/admin-listed-files.test_depends := core/testing
interface/admin-listed-files.tests := interface/admin-listed-files/dimension_rom_routes_test interface/admin-listed-files/listed_file_routes_test
# The routes through the frame and a connection, with what the frame stands on.
interface/admin-listed-files/listed_file_routes_test.sources = interface/admin-listed-files/listed_file_routes_test.cpp interface/admin-listed-files/listed_file_routes.cpp interface/admin-listed-files/listed_files.cpp core/testing/allocation_failure.cpp $(interface/admin-frame/stack_sources)
interface/admin-listed-files/dimension_rom_routes_test.sources = interface/admin-listed-files/dimension_rom_routes_test.cpp interface/admin-listed-files/dimension_rom_routes.cpp interface/admin-listed-files/listed_file_routes.cpp interface/admin-listed-files/listed_files.cpp $(interface/admin-frame/stack_sources) interface/admin-frame/json_bodies.cpp
