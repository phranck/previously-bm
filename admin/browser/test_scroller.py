"""NeXT's scroller, held to what there actually is to scroll.

A knob says there is more than the view shows. One that stays when there is
nothing more, or does not come when there is, is a scroller telling the reader
something false, and nothing short of a browser laying the page out can see it.
"""

#: What the scroller of Preferences' panel says against what its view holds:
#: how far the content runs past the view, and whether the knob is shown.
PANEL = """() => {
  const scroller = document.querySelector("nx-window[name=preferences] nx-scroller:not(.modules)");
  const view = scroller.view;
  return { over: view.scrollHeight - view.clientHeight,
           shown: !scroller.bars.down.knob.hidden };
}"""

#: Opens Preferences at the height it is given, in the desk's pixels.
OPEN_SHORT = """(height) => {
  const window_ = document.querySelector("nx-window[name=preferences]");
  window_.open();
  window_.style.height = height + "px";
}"""

#: Picks the module of Preferences it is given by its `value`, as a click on
#: its cell does.
PICK = """(module) => {
  document.querySelector(`nx-window[name=preferences] .module[value=${module}]`).click();
}"""

#: A Preferences window short enough that the Notifications module's two
#: groups run past its panel while the list of six languages still fits.
#: Measured in Playwright's WebKit: the panel's view is 143 tall, the two
#: groups 192 and the six rows of the list 90, so neither is within a rounding
#: of the line.
SHORT = 300


def choose(desk, settle, module):
    """Picks a module of Preferences, as a click on its cell does.

    @param desk the page, on the desk, with Preferences open.
    @param settle the fixture of that name, which waits for the panel's
        scroller to hear of the change.
    @param module str, the module's `value`, such as `monitor`.
    @returns dict, what `PANEL` reads once the panel has settled.
    """
    desk.evaluate(PICK, module)
    settle()
    return desk.evaluate(PANEL)


def test_the_knob_follows_the_module_preferences_shows(desk, settle):
    """Changing module shows one page and hides the other, which changes how
    much there is to scroll without changing the size of anything the
    scroller was watching. The knob has to follow all the same, both ways."""
    desk.evaluate(OPEN_SHORT, SHORT)
    settle()

    notifications = choose(desk, settle, "notifications")
    assert notifications["over"] > 0, "the two groups should run past a window this short"
    assert notifications["shown"]

    languages = choose(desk, settle, "localization")
    assert languages["over"] <= 0, "the list of languages should fit a window this short"
    assert not languages["shown"], "the knob stayed after its content went"

    again = choose(desk, settle, "notifications")
    assert again["shown"], "the knob did not come back with the content"
