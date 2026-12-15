# boards/desktop/admin: The admin on the desktop, whole: its machine, its password and its configuration in memory, and its HTTP server on the host's sockets.

MODULES += boards/desktop/admin
boards/desktop/admin.desktop := 1
boards/desktop/admin.interface := boards/desktop/admin/admin_server.hpp boards/desktop/admin/desktop_admin.hpp boards/desktop/admin/host_peer.hpp boards/desktop/admin/host_platform.hpp
boards/desktop/admin.sources := boards/desktop/admin/admin_server.cpp boards/desktop/admin/desktop_admin.cpp boards/desktop/admin/host_peer.cpp boards/desktop/admin/host_platform.cpp
boards/desktop/admin.depends := boards/desktop/network host interface/admin-access interface/admin-board interface/admin-crypto interface/admin-disks interface/admin-emulator interface/admin-frame interface/admin-listed-files interface/admin-machine interface/admin-software interface/admin-update
boards/desktop/admin.test_depends := core/testing
boards/desktop/admin.tests := boards/desktop/admin/admin_server_test
# Sorted, because sorting drops a file two of the sets share, such as the query's reader, which would otherwise be linked twice.
boards/desktop/admin/admin_server_test.sources = $(sort boards/desktop/admin/admin_server_test.cpp $(boards/desktop/admin.sources) $(interface/admin-board/board_sources) $(interface/admin-emulator/emulator_sources) $(interface/admin-machine/routes_sources) interface/admin-frame/stream_count.cpp boards/desktop/network/host_network.cpp $(interface/admin-frame/stack_sources) interface/admin-frame/server.cpp interface/admin-frame/json_bodies.cpp $(interface/admin-disks.sources) $(interface/admin-listed-files.sources) $(interface/admin-software.sources) $(interface/admin-fetch.sources) $(interface/admin-update.sources) $(interface/admin-update/update_sources) interface/admin-crypto/sha1.cpp interface/admin-crypto/sha256.cpp core/text/base64.cpp core/next/next_folder.cpp core/next/next_images.cpp core/next/next_ufs.cpp core/text/text_line.cpp)
# The PNG writer of the routes about the NeXT links the host's zlib.
boards/desktop/admin/admin_server_test.flags := -lz
