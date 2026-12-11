# interface/f12: The Cockpit as data, its entries, panels, controls and questions, the check of the Administration panel's two admin password entries, the messages why the NeXT stopped, the notifications over the NeXT's picture, the keys and clicks that move through them, where the approved mockup puts every part, the picture drawn of it, the notifications' turn on the emulator's thread, and the Wi-Fi file the Network panel reads and writes. The menu's and the messages' turns are interface/f12/front's. What the Network panel keeps and writes beyond its values is interface/f12/network's, what the Administration panel keeps and writes beyond its values is interface/f12/administration's, and what Insert Disk... and New Blank Disk... do with the card is interface/f12/disks'.

MODULES += interface/f12
interface/f12.interface := interface/f12/admin_password.hpp interface/f12/menu_area.hpp interface/f12/menu_input.hpp interface/f12/menu_layout.hpp interface/f12/menu_message.hpp interface/f12/menu_picture.hpp interface/f12/menu_pointer.hpp interface/f12/menu_settings.hpp interface/f12/menu_structure.hpp interface/f12/menu_target.hpp interface/f12/menu_values.hpp interface/f12/panel_order.hpp interface/f12/panel_place.hpp interface/f12/wifi_file.hpp interface/f12/notification_layout.hpp interface/f12/notifications.hpp interface/f12/notification_picture.hpp interface/f12/zone_map.hpp
interface/f12.sources := interface/f12/admin_password.cpp interface/f12/menu_input.cpp interface/f12/menu_layout.cpp interface/f12/menu_message.cpp interface/f12/menu_picture.cpp interface/f12/menu_pointer.cpp interface/f12/menu_settings.cpp interface/f12/menu_structure.cpp interface/f12/menu_target.cpp interface/f12/menu_values.cpp interface/f12/panel_order.cpp interface/f12/panel_place.cpp interface/f12/wifi_file.cpp interface/f12/notification_layout.cpp interface/f12/notifications.cpp interface/f12/notification_picture.cpp interface/f12/notification_front.cpp interface/f12/second_notice.cpp interface/f12/zone_map.cpp
interface/f12.depends := core/concurrency core/cooling core/input core/memory core/network core/next core/numbers core/settings core/storage core/text emulator/previous/machine host interface/admin-access interface/admin-disks interface/admin-machine interface/nextstep
interface/f12.test_depends := core/picture core/testing interface/admin-frame
interface/f12.tests := interface/f12/admin_password_test interface/f12/menu_area_test interface/f12/menu_input_test interface/f12/menu_layout_test interface/f12/menu_message_test interface/f12/menu_picture_test interface/f12/menu_pointer_test interface/f12/menu_settings_test interface/f12/menu_structure_test interface/f12/menu_target_test interface/f12/panel_order_test interface/f12/panel_place_test interface/f12/wifi_file_test interface/f12/notification_layout_test interface/f12/notifications_test interface/f12/notification_picture_test interface/f12/notification_front_test interface/f12/second_notice_test interface/f12/utcp_switch_test interface/f12/zone_map_test
# What the menu's input needs to choose from: the card's disk images (core/next/next_browser.hpp) and the sizes of a blank disk (core/next/next_blanks.hpp).
interface/f12/choose_sources := core/next/next_blanks.cpp core/next/next_browser.cpp core/next/next_folder.cpp core/next/next_images.cpp core/next/next_rows.cpp core/text/any_case.cpp
interface/f12/menu_structure_test.sources := interface/f12/menu_structure_test.cpp interface/f12/menu_structure.cpp
# The admin's password rule, which the two entries are checked against, and the panel's layout, whose note states the rule. Expanded when a rule is made, as interface/admin-access/module.mk may be read after this one.
interface/f12/admin_password_test.sources = interface/f12/admin_password_test.cpp interface/f12/admin_password.cpp interface/f12/menu_layout.cpp interface/f12/menu_structure.cpp $(interface/admin-access/password_sources)
# What the menu's keys and clicks need, which its input's test and the UTCP switch's build on: the check of the admin password entries among them, with the admin's rule. Expanded when a rule is made, as interface/admin-access/module.mk may be read after this one.
interface/f12/input_sources = interface/f12/menu_input.cpp interface/f12/admin_password.cpp interface/f12/panel_order.cpp interface/f12/menu_layout.cpp interface/f12/menu_structure.cpp interface/f12/menu_values.cpp $(interface/f12/choose_sources) $(interface/admin-access/password_sources)
interface/f12/menu_input_test.sources = interface/f12/menu_input_test.cpp $(interface/f12/input_sources)
interface/f12/utcp_switch_test.sources = interface/f12/utcp_switch_test.cpp $(interface/f12/input_sources)
interface/f12/panel_order_test.sources := interface/f12/panel_order_test.cpp interface/f12/panel_order.cpp interface/f12/menu_structure.cpp
interface/f12/menu_layout_test.sources := interface/f12/menu_layout_test.cpp interface/f12/menu_layout.cpp interface/f12/menu_structure.cpp
interface/f12/panel_place_test.sources := interface/f12/panel_place_test.cpp interface/f12/panel_place.cpp interface/f12/menu_layout.cpp interface/f12/menu_structure.cpp core/text/text_line.cpp
interface/f12/wifi_file_test.sources := interface/f12/wifi_file_test.cpp interface/f12/wifi_file.cpp core/storage/shared_files.cpp core/network/wifi_config.cpp core/storage/open_file.cpp core/text/span_writer.cpp
interface/f12/notification_layout_test.sources := interface/f12/notification_layout_test.cpp interface/f12/notification_layout.cpp
interface/f12/menu_pointer_test.sources := interface/f12/menu_pointer_test.cpp interface/f12/menu_pointer.cpp
# Whether the Pi shows the menu's picture at its scale: core/picture's border round a picture shown in place of the emulator's.
interface/f12/zone_map_test.sources := interface/f12/zone_map_test.cpp interface/f12/zone_map.cpp interface/nextstep/canvas.cpp
interface/f12/menu_area_test.sources := interface/f12/menu_area_test.cpp core/picture/view_layout.cpp core/hdmi/edid.cpp core/hdmi/video_modes.cpp
# What the menu's values filled from the settings need, which the settings' test and the Administration panel's (interface/f12/administration) build on. Expanded when a rule is made, as interface/admin-machine/module.mk may be read after this one.
interface/f12/settings_sources = interface/f12/menu_settings.cpp interface/f12/menu_structure.cpp core/cooling/fan_policy.cpp core/settings/settings_table.cpp interface/f12/menu_values.cpp core/text/utf8.cpp core/network/wifi_config.cpp core/next/next_images.cpp core/text/span_writer.cpp core/text/text_line.cpp interface/admin-machine/previous_config.cpp $(interface/admin-machine/settings_sources)
interface/f12/menu_settings_test.sources = interface/f12/menu_settings_test.cpp interface/admin-frame/start_guard.cpp core/network/time_zone.cpp $(interface/f12/settings_sources)
# What draws the menu, which its picture's test and its clicks' test build
# on. Expanded when a rule is made, since interface/nextstep/module.mk is
# read after this one.
interface/f12/drawing_sources = interface/f12/menu_picture.cpp interface/f12/zone_map.cpp interface/f12/panel_place.cpp interface/f12/menu_input.cpp interface/f12/admin_password.cpp interface/f12/panel_order.cpp interface/f12/menu_layout.cpp interface/f12/menu_structure.cpp interface/f12/menu_values.cpp $(interface/f12/choose_sources) $(interface/nextstep.sources) core/next/next_choices.cpp core/text/text_line.cpp $(interface/admin-access/password_sources)
interface/f12/menu_picture_test.sources = interface/f12/menu_picture_test.cpp $(interface/f12/drawing_sources)
interface/f12/menu_target_test.sources = interface/f12/menu_target_test.cpp interface/f12/menu_target.cpp $(interface/f12/drawing_sources)
interface/f12/menu_message_test.sources = interface/f12/menu_message_test.cpp interface/f12/menu_message.cpp $(interface/f12/drawing_sources)
# What lays the notifications out: their stack, their words and where they stand.
interface/f12/notification_sources := interface/f12/notifications.cpp interface/f12/notification_layout.cpp interface/f12/menu_layout.cpp interface/f12/menu_structure.cpp core/text/text_line.cpp core/text/utf8.cpp
interface/f12/notifications_test.sources := interface/f12/notifications_test.cpp $(interface/f12/notification_sources) interface/nextstep/canvas.cpp interface/nextstep/text.cpp interface/nextstep/truetype.cpp
interface/f12/notification_picture_test.sources = interface/f12/notification_picture_test.cpp interface/f12/notification_picture.cpp $(interface/f12/notification_sources) $(interface/nextstep.sources)
# The front's test stands in for the board's clock itself (prvsly_time()); the machine's state holds the counts of the notifications posted.
interface/f12/notification_front_test.sources = interface/f12/notification_front_test.cpp interface/f12/notification_front.cpp interface/f12/notification_picture.cpp emulator/previous/machine/state.cpp core/next/next_images.cpp core/text/any_case.cpp $(interface/f12/notification_sources) $(interface/nextstep.sources)
# The notice on a one-screen NeXT's second display, drawn in the kit's face.
interface/f12/second_notice_test.sources = interface/f12/second_notice_test.cpp interface/f12/second_notice.cpp core/text/utf8.cpp $(interface/nextstep.sources)

# stb_truetype's header as a system's, as interface/nextstep/module.mk gives its tests.
interface/f12/menu_picture_test.flags := -isystem third_party/stb
interface/f12/menu_target_test.flags := -isystem third_party/stb
interface/f12/menu_message_test.flags := -isystem third_party/stb
interface/f12/notifications_test.flags := -isystem third_party/stb
interface/f12/notification_picture_test.flags := -isystem third_party/stb
interface/f12/notification_front_test.flags := -isystem third_party/stb
interface/f12/second_notice_test.flags := -isystem third_party/stb
