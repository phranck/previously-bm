# interface/f12/network: The F12 menu's Network panel beyond its values: the Wi-Fi file as the menu opened, the networks a scan found, what the panel changed, and what it writes as the menu closes.

MODULES += interface/f12/network
interface/f12/network.interface := interface/f12/network/network_panel.hpp
interface/f12/network.sources := interface/f12/network/network_panel.cpp
interface/f12/network.depends := core/network core/settings core/text host interface/admin-frame interface/f12
interface/f12/network.test_depends := core/testing
interface/f12/network.tests := interface/f12/network/network_panel_test
# The panel, the values it fills and the list's rows, which the menu's drawing gives (interface/f12/drawing_sources),
# each source once, as the drawing's and the admin's settings' share some.
interface/f12/network/network_panel_test.sources = $(sort interface/f12/network/network_panel_test.cpp interface/f12/network/network_panel.cpp \
  interface/f12/menu_settings.cpp interface/f12/wifi_file.cpp $(interface/f12/drawing_sources) core/network/wifi_config.cpp \
  core/storage/open_file.cpp core/storage/shared_files.cpp core/text/span_writer.cpp interface/admin-frame/start_guard.cpp interface/admin-machine/previous_config.cpp \
  $(interface/admin-machine/settings_sources))
# stb_truetype's header as a system's, and the test build's switch, as interface/f12's tests have them.
interface/f12/network/network_panel_test.flags := -isystem third_party/stb -DPRVSLY_TEST_API=1
