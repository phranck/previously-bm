/* What the backend answering this page offers it, as the backend says itself.
 *
 * The page is the same on the Python service and on the kernel's admin, and
 * two of the things it can show stand on a route only some backends have: the
 * Terminal on GET /api/terminal, and the Installer's requests on POST
 * /api/setup. The member `capabilities` of /api/status and /api/setup says
 * which of the two this backend has, and nothing that needs one it lacks is
 * offered or asked for. Every other window, the Installer's list of systems
 * and its copies included, stands on routes both backends have.
 */

/** @typedef {import("../answers.js").Capabilities} Capabilities */

/** What each capability is called, as the member of `capabilities` names it. */
const Capability = /** @type {const} */ ({
  /** The Terminal and the shell session it opens on GET /api/terminal. */
  Terminal: "terminal",
  /** The Installer's requests to POST /api/setup: installing, updating and
   *  removing the emulator, and fetching and removing a system. */
  Setup: "setup",
});

/** One of Capability. @typedef {typeof Capability[keyof typeof Capability]} CapabilityName */

/**
 * What an answer without `capabilities` offers: both.
 *
 * Only an older Python service answers without the member. The kernel's admin
 * serves the page it was built with, and every such admin writes the member
 * into each status and each setup, while the Python service has both routes
 * on every machine it runs on. So the one backend that can leave the member
 * out is one that offers both, and reading its silence as "neither" would take
 * the Terminal and the Installer away from it.
 * @type {Readonly<Capabilities>}
 */
const WITHOUT_THE_MEMBER = Object.freeze({ terminal: true, setup: true });

/** The windows that are offered only with a capability, by the `name` of the
 *  nx-window, with the capability each needs. A window not named here needs
 *  none.
 *  @type {Readonly<Record<string, CapabilityName>>} */
const WINDOWS_NEEDING = Object.freeze({ terminal: Capability.Terminal });

/** What the last answer said, or null before any has. While it is null
 *  nothing that needs a capability is offered, because nothing is known about
 *  a backend that has not answered yet.
 *  @type {Capabilities | null} */
let heard = null;

/** Who is told when what is offered changes, in the order they asked.
 *  @type {(() => void)[]} */
const listeners = [];

/**
 * Takes in what a status or a setup answered about the backend.
 * @param {{capabilities?: Capabilities}} answer - What /api/status or
 *   /api/setup answered, or an outcome that carries either. An answer without
 *   the member offers both (`WITHOUT_THE_MEMBER`), and a member that is not
 *   `true` inside the object is a capability the backend lacks.
 *
 * Every listener is told once the first answer is in, and again whenever an
 * answer says something different from the one before, as a backend that
 * changes under the page does.
 */
function heardCapabilities(answer) {
  const said = answer.capabilities ?? WITHOUT_THE_MEMBER;
  const now = { terminal: said.terminal === true, setup: said.setup === true };
  const changed = heard === null
    || heard.terminal !== now.terminal || heard.setup !== now.setup;
  heard = now;
  if (changed) for (const listener of listeners) listener();
}

/**
 * Whether the backend offers a capability, as far as the last answer said.
 * @param {CapabilityName} capability - One of Capability.
 * @returns {boolean} True only once an answer has said so; false before the
 *   first answer, and false where the backend lacks it.
 */
function offers(capability) {
  return heard?.[capability] === true;
}

/**
 * Whether anything is known about the backend yet.
 * @returns {boolean} False until the first status or setup has arrived.
 */
function capabilitiesKnown() {
  return heard !== null;
}

/**
 * Whether a window is offered at all: shown among the applications, and
 * opened by them.
 * @param {string} name - The `name` of its nx-window, such as "terminal".
 * @returns {boolean} True for a window that needs no capability, and for one
 *   whose capability the backend offers; false otherwise, before the first
 *   answer included.
 */
function offersWindow(name) {
  const needs = WINDOWS_NEEDING[name];
  return needs === undefined || offers(needs);
}

/**
 * Asks to be told whenever what is offered changes.
 * @param {() => void} listener - Called after the change, with `offers`
 *   already answering for it. Never taken away, because every listener is a
 *   window of the page, which lasts as long as the page.
 */
function whenCapabilitiesChange(listener) {
  listeners.push(listener);
}

export {
  Capability,
  WITHOUT_THE_MEMBER,
  heardCapabilities,
  offers,
  capabilitiesKnown,
  offersWindow,
  whenCapabilitiesChange,
};
