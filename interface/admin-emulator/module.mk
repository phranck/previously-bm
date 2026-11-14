# interface/admin-emulator: The admin's routes about the emulated NeXT: starting, stopping and restarting it, a picture of its screen as a PNG, and the pictures kept, over an emulator and a place for pictures that each board gives.

MODULES += interface/admin-emulator
interface/admin-emulator.interface := interface/admin-emulator/emulator_routes.hpp interface/admin-emulator/emulator_source.hpp interface/admin-emulator/fixed_emulator.hpp interface/admin-emulator/kiosk.hpp interface/admin-emulator/kiosk_job.hpp interface/admin-emulator/memory_pictures.hpp interface/admin-emulator/pictures.hpp
interface/admin-emulator.sources := interface/admin-emulator/emulator_routes.cpp interface/admin-emulator/kiosk.cpp interface/admin-emulator/kiosk_job.cpp interface/admin-emulator/pictures.cpp
interface/admin-emulator.depends := core/memory core/next core/png core/storage core/text interface/admin-frame interface/admin-http interface/admin-json
interface/admin-emulator.test_depends := core/testing
interface/admin-emulator.tests := interface/admin-emulator/emulator_routes_test interface/admin-emulator/kiosk_test interface/admin-emulator/pictures_test
interface/admin-emulator/kiosk_test.sources := interface/admin-emulator/kiosk_test.cpp interface/admin-emulator/kiosk.cpp
interface/admin-emulator/pictures_test.sources := interface/admin-emulator/pictures_test.cpp interface/admin-emulator/pictures.cpp core/text/any_case.cpp core/testing/allocation_failure.cpp
# The routes through the frame, with what the frame stands on; the PNG writer links the host's zlib.
interface/admin-emulator/emulator_sources = interface/admin-emulator/emulator_routes.cpp interface/admin-emulator/kiosk.cpp interface/admin-emulator/kiosk_job.cpp interface/admin-emulator/pictures.cpp core/png/png_writer.cpp interface/admin-http/query.cpp
interface/admin-emulator/emulator_routes_test.sources = interface/admin-emulator/emulator_routes_test.cpp $(interface/admin-emulator/emulator_sources) $(interface/admin-frame/stack_sources) core/testing/allocation_failure.cpp
interface/admin-emulator/emulator_routes_test.flags := -lz
