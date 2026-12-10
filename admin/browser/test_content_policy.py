"""The page under the policy the kernel's admin sends with a document.

The policy names what a document may load: its own scripts, styles, pictures,
faces, sounds and calls, the pictures it makes itself, and the inline styles of
its markup. Anything else is refused, and a page that cannot be loaded whole
under it breaks on the Pi. So the desk is opened under the policy with every
window up and the chime loaded, and nothing may be refused. An inline script
put into the page is, and the page cannot be put into a frame.

The kernel's admin has no terminal, so a page it serves opens no socket.
"""

import re

from conftest import ADMIN

#: What the notifications play, named once in `notifications.js`.
NOTIFICATIONS = ADMIN.parent / "previously-admin" / "interface" / "app" / "notifications.js"

#: The chime's address in `NOTIFICATIONS`.
CHIME_DECLARATION = re.compile(r'const CHIME = "([^"]+)";')

#: Opens every window on the desk.
OPEN_EVERY_WINDOW = (
    "() => document.querySelectorAll('nx-window').forEach((window_) => window_.open())")

#: Loads a sound the way the notifications play one. Takes its address.
LOAD_SOUND = """(address) => new Promise((resolve) => {
  const sound = new Audio(address);
  sound.addEventListener("canplaythrough", () => resolve(true), { once: true });
  sound.addEventListener("error", () => resolve(false), { once: true });
  sound.load();
})"""

#: Puts an inline script into the page, which would set `window.injected`.
INJECT_A_SCRIPT = """() => {
  const script = document.createElement("script");
  script.textContent = "window.injected = true;";
  document.body.append(script);
  return window.injected === true;
}"""

#: Every refusal since the page began.
VIOLATIONS = "() => window.violations"

#: How long a load the policy refuses may take to be reported, in
#: milliseconds.
REFUSAL_MS = 1_000


def chime():
    """@returns str, the address of the chime, as `NOTIFICATIONS` names it."""
    declared = CHIME_DECLARATION.search(NOTIFICATIONS.read_text(encoding="utf-8"))
    assert declared, "%s names no CHIME" % NOTIFICATIONS
    return declared.group(1)


def test_the_desk_with_every_window_loads_nothing_the_policy_refuses(policed_desk, settle):
    """Scripts, styles, pictures, faces, the calls to the service and the
    chime all come from the page's own origin."""
    policed_desk.evaluate(OPEN_EVERY_WINDOW)
    settle()
    assert policed_desk.evaluate(LOAD_SOUND, chime()), "the chime does not load"
    policed_desk.wait_for_timeout(REFUSAL_MS)

    assert policed_desk.evaluate(VIOLATIONS) == []


def test_an_inline_script_put_into_the_page_is_refused(policed_desk):
    """The policy is enforced, so a script that is not one of the page's own
    files never runs, and the refusal names the scripts' directive."""
    assert not policed_desk.evaluate(INJECT_A_SCRIPT)

    refused = policed_desk.evaluate(VIOLATIONS)
    assert [each["directive"].startswith("script-src") for each in refused] == [True]


def test_the_page_cannot_be_put_into_a_frame(policed_desk):
    """Another page that frames the desk gets an empty frame."""
    framing = policed_desk.context.new_page()
    framing.set_content('<iframe src="%s"></iframe>' % policed_desk.url)
    framing.wait_for_timeout(REFUSAL_MS)

    assert framing.frame_locator("iframe").locator("nx-window").count() == 0
