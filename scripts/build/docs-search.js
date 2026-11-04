/**
 * @file The search field's keys. Command-K, or Control-K on a keyboard
 * without a Command key, gives the search field the focus from anywhere on a
 * page, and the field shows those keys as keycaps at its right while it is not
 * in use (scripts/build/docs.css hides them then). Escape takes the focus away
 * again: Doxygen's search/search.js does that when the key is let go in the
 * field, closing the results with it, so nothing here handles it.
 * scripts/build/docs.py loads this script on every page.
 *
 * Doxygen's menu.js copies the search box as HTML once the page has loaded,
 * and again whenever the layout changes between narrow and wide, so the field
 * is a new element each time. This script runs before menu.js, which puts the
 * keycaps and the field's shortcut into that copy, and it looks the field up
 * at each key press rather than holding on to one.
 */

/** The search field Doxygen writes into every page. */
const SEARCH_FIELD_ID = "MSearchField";

/** The box around it, which Doxygen's menu.js moves with the layout. */
const SEARCH_BOX_ID = "MSearchBox";

/** The key that reaches the field together with Command or Control. */
const SEARCH_KEY = "k";

/** The class docs.css draws the keycaps with. */
const KEYCAPS_CLASS = "search-keys";

/** The keys as their caps show them, with a Command key and without one. */
const COMMAND_KEYCAPS = ["⌘", "K"];
const CONTROL_KEYCAPS = ["Ctrl", "K"];

/** The keys as aria-keyshortcuts names them, with a Command key and without one. */
const COMMAND_SHORTCUT = "Meta+K";
const CONTROL_SHORTCUT = "Control+K";

/**
 * Whether the reader's keyboard has a Command key, which only Apple's have.
 *
 * @returns {boolean} True on a Mac, an iPhone or an iPad.
 */
function hasCommandKey() {
  const platform = navigator.userAgentData?.platform ?? navigator.platform;
  return /mac|iphone|ipad/i.test(platform);
}

/**
 * Puts the keycaps into the search box, after the field.
 *
 * @param {HTMLElement} box - The search box.
 * @param {string[]} keys - The keys as their caps show them.
 */
function showKeycaps(box, keys) {
  const caps = document.createElement("span");
  caps.className = KEYCAPS_CLASS;
  caps.setAttribute("aria-hidden", "true");
  for (const key of keys) {
    const cap = document.createElement("kbd");
    cap.textContent = key;
    caps.append(cap);
  }
  box.append(caps);
}

/**
 * Makes the search field reachable by its keys and shows them in it. A page
 * without a search field is left as it is.
 */
function reachSearchByKeys() {
  const box = document.getElementById(SEARCH_BOX_ID);
  const field = document.getElementById(SEARCH_FIELD_ID);
  if (!field || !box) return;
  const command = hasCommandKey();
  showKeycaps(box, command ? COMMAND_KEYCAPS : CONTROL_KEYCAPS);
  field.setAttribute("aria-keyshortcuts", command ? COMMAND_SHORTCUT : CONTROL_SHORTCUT);
  document.addEventListener("keydown", (event) => {
    const modifier = command ? event.metaKey : event.ctrlKey;
    const current = document.getElementById(SEARCH_FIELD_ID);
    if (!modifier || event.key.toLowerCase() !== SEARCH_KEY || !current) return;
    event.preventDefault();
    current.focus();
    current.select();
  });
}

document.addEventListener("DOMContentLoaded", reachSearchByKeys);
