# interface/admin-kernel: A new kernel put on the card through the admin: the route that takes it as the body of one request, the upload and the kernel on its way that hand it to the card, which a release's download shares, and the order in which it takes the old kernel's place; config.txt's arm_boost line, with the boards it raises to 1800 MHz; and the public key a release's signature is checked with.

MODULES += interface/admin-kernel
interface/admin-kernel.interface := interface/admin-kernel/config_lines.hpp interface/admin-kernel/arm_boost.hpp interface/admin-kernel/kernel_place.hpp interface/admin-kernel/prefix_switch.hpp interface/admin-kernel/kernel_blocks.hpp interface/admin-kernel/kernel_routes.hpp interface/admin-kernel/kernel_store.hpp interface/admin-kernel/kernel_upload.hpp interface/admin-kernel/memory_config_files.hpp interface/admin-kernel/memory_kernel_store.hpp interface/admin-kernel/release_key.hpp
interface/admin-kernel.sources := interface/admin-kernel/arm_boost.cpp interface/admin-kernel/kernel_place.cpp interface/admin-kernel/prefix_switch.cpp interface/admin-kernel/kernel_routes.cpp interface/admin-kernel/kernel_blocks.cpp interface/admin-kernel/kernel_upload.cpp
interface/admin-kernel.depends := interface/admin-crypto interface/admin-frame interface/admin-http
interface/admin-kernel.test_depends := core/testing
interface/admin-kernel.tests := interface/admin-kernel/arm_boost_test interface/admin-kernel/kernel_install_test interface/admin-kernel/kernel_place_test interface/admin-kernel/kernel_routes_test interface/admin-kernel/kernel_upload_test interface/admin-kernel/prefix_switch_test
interface/admin-kernel/arm_boost_test.sources := interface/admin-kernel/arm_boost_test.cpp interface/admin-kernel/arm_boost.cpp interface/admin-kernel/kernel_place.cpp interface/admin-kernel/prefix_switch.cpp interface/admin-crypto/sha256.cpp
interface/admin-kernel/kernel_place_test.sources := interface/admin-kernel/kernel_place_test.cpp interface/admin-kernel/kernel_place.cpp interface/admin-crypto/sha256.cpp
interface/admin-kernel/kernel_upload_test.sources = interface/admin-kernel/kernel_upload_test.cpp interface/admin-kernel/kernel_upload.cpp interface/admin-kernel/kernel_blocks.cpp $(interface/admin-frame/stack_sources)
# The route alone, through the frame, and through a connection, with what the frame stands on.
interface/admin-kernel/kernel_routes_test.sources = interface/admin-kernel/kernel_routes_test.cpp interface/admin-kernel/kernel_routes.cpp interface/admin-kernel/kernel_upload.cpp interface/admin-kernel/kernel_blocks.cpp $(interface/admin-frame/stack_sources)
# Whole installs over a card as make card makes it, and POST /api/reboot through the frame on a card whose kernel/ is empty.
interface/admin-kernel/kernel_install_test.sources = interface/admin-kernel/kernel_install_test.cpp interface/admin-kernel/kernel_place.cpp interface/admin-kernel/prefix_switch.cpp $(interface/admin-frame/stack_sources)
interface/admin-kernel/prefix_switch_test.sources := interface/admin-kernel/prefix_switch_test.cpp interface/admin-kernel/prefix_switch.cpp interface/admin-kernel/kernel_place.cpp interface/admin-crypto/sha256.cpp
