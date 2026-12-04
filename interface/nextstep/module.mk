# interface/nextstep: Drawing in Previously's NeXTSTEP look into an RGB565 picture, out of the admin's kit.

MODULES += interface/nextstep
interface/nextstep.interface := interface/nextstep/browser.hpp interface/nextstep/button.hpp interface/nextstep/canvas.hpp interface/nextstep/field.hpp interface/nextstep/group.hpp interface/nextstep/leds.hpp interface/nextstep/list.hpp interface/nextstep/edges.hpp interface/nextstep/frame.hpp interface/nextstep/menu.hpp interface/nextstep/pictures.hpp interface/nextstep/popup.hpp interface/nextstep/scrolled_list.hpp interface/nextstep/scroller.hpp interface/nextstep/slider.hpp interface/nextstep/text.hpp interface/nextstep/thing.hpp interface/nextstep/trough.hpp interface/nextstep/two_state.hpp interface/nextstep/window.hpp interface/nextstep/test_screen.hpp
interface/nextstep.sources := interface/nextstep/browser.cpp interface/nextstep/button.cpp interface/nextstep/canvas.cpp interface/nextstep/field.cpp interface/nextstep/group.cpp interface/nextstep/leds.cpp interface/nextstep/list.cpp interface/nextstep/edges.cpp interface/nextstep/frame.cpp interface/nextstep/menu.cpp interface/nextstep/pictures.cpp interface/nextstep/popup.cpp interface/nextstep/scrolled_list.cpp interface/nextstep/scroller.cpp interface/nextstep/slider.cpp interface/nextstep/text.cpp interface/nextstep/thing.cpp interface/nextstep/trough.cpp interface/nextstep/truetype.cpp interface/nextstep/two_state.cpp interface/nextstep/window.cpp
interface/nextstep.depends := core/memory core/picture core/text host
interface/nextstep.test_depends := core/testing
interface/nextstep.tests := interface/nextstep/nextstep_test interface/nextstep/window_test interface/nextstep/menu_test interface/nextstep/controls_test interface/nextstep/parts_test interface/nextstep/moving_test interface/nextstep/browser_test interface/nextstep/scrolled_list_test interface/nextstep/leds_test interface/nextstep/popup_test
interface/nextstep/nextstep_test.sources := interface/nextstep/nextstep_test.cpp interface/nextstep/canvas.cpp interface/nextstep/edges.cpp interface/nextstep/text.cpp interface/nextstep/truetype.cpp core/text/utf8.cpp
interface/nextstep/window_test.sources := interface/nextstep/window_test.cpp interface/nextstep/canvas.cpp interface/nextstep/frame.cpp interface/nextstep/pictures.cpp interface/nextstep/text.cpp interface/nextstep/truetype.cpp interface/nextstep/window.cpp core/text/utf8.cpp

# stb_truetype's header as a system's, so its code is held to its own
# standard and not the bar's; scripts/build/kernel.mk gives the kernels the same.
interface/nextstep/nextstep_test.flags := -isystem third_party/stb
interface/nextstep/window_test.flags := -isystem third_party/stb
interface/nextstep/menu_test.sources := interface/nextstep/menu_test.cpp interface/nextstep/canvas.cpp interface/nextstep/edges.cpp interface/nextstep/menu.cpp interface/nextstep/text.cpp interface/nextstep/truetype.cpp core/text/utf8.cpp
interface/nextstep/menu_test.flags := -isystem third_party/stb
interface/nextstep/controls_test.sources := interface/nextstep/controls_test.cpp interface/nextstep/button.cpp interface/nextstep/canvas.cpp interface/nextstep/edges.cpp interface/nextstep/pictures.cpp interface/nextstep/text.cpp interface/nextstep/truetype.cpp interface/nextstep/two_state.cpp core/text/utf8.cpp
interface/nextstep/controls_test.flags := -isystem third_party/stb
interface/nextstep/parts_test.sources := interface/nextstep/parts_test.cpp interface/nextstep/canvas.cpp interface/nextstep/edges.cpp interface/nextstep/field.cpp interface/nextstep/frame.cpp interface/nextstep/group.cpp interface/nextstep/list.cpp interface/nextstep/pictures.cpp interface/nextstep/text.cpp interface/nextstep/thing.cpp interface/nextstep/truetype.cpp core/text/utf8.cpp
interface/nextstep/parts_test.flags := -isystem third_party/stb
interface/nextstep/browser_test.sources := interface/nextstep/browser_test.cpp interface/nextstep/browser.cpp interface/nextstep/canvas.cpp interface/nextstep/edges.cpp interface/nextstep/frame.cpp interface/nextstep/list.cpp interface/nextstep/pictures.cpp interface/nextstep/scrolled_list.cpp interface/nextstep/scroller.cpp interface/nextstep/text.cpp interface/nextstep/trough.cpp interface/nextstep/truetype.cpp core/text/utf8.cpp
interface/nextstep/browser_test.flags := -isystem third_party/stb
interface/nextstep/moving_test.sources := interface/nextstep/moving_test.cpp interface/nextstep/canvas.cpp interface/nextstep/edges.cpp interface/nextstep/frame.cpp interface/nextstep/pictures.cpp interface/nextstep/scroller.cpp interface/nextstep/slider.cpp interface/nextstep/text.cpp interface/nextstep/trough.cpp interface/nextstep/truetype.cpp core/text/utf8.cpp
interface/nextstep/moving_test.flags := -isystem third_party/stb
interface/nextstep/scrolled_list_test.sources := interface/nextstep/scrolled_list_test.cpp interface/nextstep/scrolled_list.cpp interface/nextstep/canvas.cpp interface/nextstep/edges.cpp interface/nextstep/frame.cpp interface/nextstep/list.cpp interface/nextstep/pictures.cpp interface/nextstep/scroller.cpp interface/nextstep/text.cpp interface/nextstep/trough.cpp interface/nextstep/truetype.cpp core/text/utf8.cpp
interface/nextstep/scrolled_list_test.flags := -isystem third_party/stb
interface/nextstep/leds_test.sources := interface/nextstep/leds_test.cpp interface/nextstep/leds.cpp interface/nextstep/canvas.cpp interface/nextstep/edges.cpp
interface/nextstep/popup_test.sources := interface/nextstep/popup_test.cpp interface/nextstep/popup.cpp interface/nextstep/menu.cpp interface/nextstep/canvas.cpp interface/nextstep/edges.cpp interface/nextstep/text.cpp interface/nextstep/truetype.cpp core/text/utf8.cpp
interface/nextstep/popup_test.flags := -isystem third_party/stb
