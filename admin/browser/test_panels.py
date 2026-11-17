"""The attention panel, answered with a real keyboard.

happy-dom says what the panel does with a key event it is handed. Only a
browser presses a focused button for Return on its own, so only here is seen
whether a dangerous panel stays unanswered with the keyboard on one of its
buttons, and whether Return that answered one question leaves the next one in
the same buttons standing. A password is typed key by key, spaces included.

Only a browser also takes the keyboard off a control that stops being drawn,
and starts the next Tab from wherever it was. So here is seen that a panel
that closes gives the keyboard back, and that Tab after the greeting of a new
desk starts at the top of the page.
"""

from conftest import FOCUS_MENU, GREETING, GREETING_MS, WINDOW

#: Puts a question to the page's panel and records its answer in
#: `window.answers`, in the order the answers come. Takes the question and
#: `"ask"` or `"askFor"`.
ASK = """([question, how]) => {
  window.answers = window.answers ?? [];
  document.getElementById("ask")[how](question).then((answer) => window.answers.push(answer));
}"""

#: Every answer the panel gave since the test began, in order.
ANSWERS = "() => window.answers"

#: Whether the panel is up.
PANEL_UP = "() => document.getElementById('ask').hasAttribute('data-open')"

#: Gives the keyboard to one of the panel's buttons. Takes `"yes"` for the
#: acting one or `"no"` for the safe one.
FOCUS_BUTTON = "(answer) => document.querySelector(`#ask [data-answer=\"${answer}\"]`).focus()"

#: How long to wait for something that must not happen, in milliseconds: long
#: enough for a click the browser makes of a key to have run.
QUIET_MS = 300

#: A question with both buttons and the acting one named.
QUESTION = {"name": "Stop", "text": ["The NeXT stops."], "confirm": "Stop", "cancel": "Cancel"}

#: The `name` of the main menu's stop in the Tab order.
MENU_STOP = """() => document.querySelector(
  'nx-menu[name=menu] > nx-menu-item[tabindex="0"]').getAttribute("name")"""

#: The `name` of what holds the keyboard, and whether the page has it at all.
HOLDER = """() => ({ name: document.activeElement?.getAttribute("name") ?? null,
                     page: document.hasFocus() })"""

#: Closes the greeting with its one button and settles once two frames are
#: drawn, by when the browser has taken the keyboard off anything the closed
#: panel no longer draws.
CLOSE_AND_DRAW = """(greeting) => new Promise((resolve) => {
  document.querySelector(greeting).close(true);
  requestAnimationFrame(() => requestAnimationFrame(() => resolve()));
})"""

#: Settles once two frames are drawn.
TWO_FRAMES = """() => new Promise((resolve) =>
  requestAnimationFrame(() => requestAnimationFrame(resolve)))"""


def ask(page, how="ask", **more):
    """Puts `QUESTION` with `more` to the page's panel.

    @param page the desk.
    @param how str, `"ask"` or `"askFor"`, the panel's method.
    @param more what the question has besides `QUESTION`, such as
        `dangerous=True`.
    """
    page.evaluate(ASK, [{**QUESTION, **more}, how])


def test_return_in_a_dangerous_panel_presses_neither_button(desk):
    """With the keyboard on the safe button or the acting one, Return answers
    nothing, and Escape gives the safe answer."""
    ask(desk, dangerous=True)

    for button in ("no", "yes"):
        desk.evaluate(FOCUS_BUTTON, button)
        desk.keyboard.press("Enter")
        desk.wait_for_timeout(QUIET_MS)
        assert desk.evaluate(ANSWERS) == [], button
        assert desk.evaluate(PANEL_UP), button

    desk.keyboard.press("Escape")
    desk.wait_for_timeout(QUIET_MS)
    assert desk.evaluate(ANSWERS) == [False]


def test_return_answers_one_question_and_not_the_next(desk):
    """Return on a panel that takes it gives the acting answer, even with the
    keyboard on the safe button, and the question after it, put in the same
    buttons, is still standing."""
    ask(desk, dangerous=False)
    ask(desk, dangerous=False)
    desk.wait_for_function(PANEL_UP)
    desk.evaluate(FOCUS_BUTTON, "no")

    desk.keyboard.press("Enter")
    desk.wait_for_timeout(QUIET_MS)

    assert desk.evaluate(ANSWERS) == [True]
    assert desk.evaluate(PANEL_UP)
    desk.keyboard.press("Escape")
    desk.wait_for_timeout(QUIET_MS)
    assert desk.evaluate(ANSWERS) == [True, False]


def test_a_password_comes_back_with_its_spaces(desk):
    """Typed into a password field, spaces before, inside and after it are
    part of the answer."""
    typed = "  pass word  "
    ask(desk, how="askFor", secret=True, dangerous=False)
    desk.wait_for_function(PANEL_UP)

    desk.keyboard.type(typed)
    desk.keyboard.press("Enter")
    desk.wait_for_function("() => (window.answers ?? []).length === 1")

    assert desk.evaluate(ANSWERS) == [typed]


def test_escape_gives_the_keyboard_back_to_the_menu_entry_that_held_it(desk):
    """A panel brought up while the keyboard is on a menu entry gives the
    entry the keyboard back when Escape answers it."""
    desk.evaluate(FOCUS_MENU)
    stop = desk.evaluate(MENU_STOP)
    ask(desk, dangerous=True)
    desk.wait_for_function(PANEL_UP)

    desk.keyboard.press("Escape")
    desk.evaluate(TWO_FRAMES)

    assert desk.evaluate(ANSWERS) == [False]
    assert desk.evaluate(HOLDER) == {"name": stop, "page": True}


def test_tab_after_the_greeting_starts_at_the_top_of_the_page(service, browser):
    """A new desk's greeting holds the keyboard on its button, and nothing held
    it before. Once the greeting is answered and drawn away, Tab lands on the
    menu, the first stop of the page, and the page keeps the keyboard."""
    context = browser.new_context(viewport=WINDOW)
    try:
        page = context.new_page()
        page.goto(service)
        page.wait_for_selector(GREETING, state="attached", timeout=GREETING_MS)
        stop = page.evaluate(MENU_STOP)

        page.evaluate(CLOSE_AND_DRAW, GREETING)
        page.keyboard.press("Tab")

        assert page.evaluate(HOLDER) == {"name": stop, "page": True}
    finally:
        context.close()
