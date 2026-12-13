# Shared browser interface

This directory contains the browser interface used by Previously's bare-metal Raspberry Pi kernel. The kernel and its admin run without Linux, Raspberry Pi OS, Python, systemd, apt, or an SSH service.

The interface runs in the user's browser. Its backend is C++ code in `interface/admin-*`, compiled into the kernel. The backend serves the interface, the HTTP API, authentication, machine and disk operations, screenshots, and kernel installation. JavaScript does not run inside the kernel.

## Where the interface is

The interface, its kit and their tests are developed in [phranck/previously-admin](https://github.com/phranck/previously-admin), which this tree mounts as the submodule `previously-admin/` at its root, pinned to a tag. That repository builds the files a browser is given, checks them, and says in its README how each is made. `scripts/build/admin_files.py` converts the files in `previously-admin/web/` into a C++ source for the kernel build, and `docs/building-and-testing.md` says how the pin moves.

`make -C admin browser PYTHON=.venv/bin/python3` runs the tests in `browser/` in headless WebKit, for what only a browser that lays the page out can show. `docs/building-and-testing.md` says what they need.

## Software

The Software folder in the File Viewer lists what the catalog offers for the system that boots. Double clicking an entry opens an Info window that says what it is. The Software module of Preferences adds, edits, removes, and restores entries, and an archive.org address dropped on its package list fills in a new entry. `previously-admin/interface/app/software.js` holds all of it, and `previously-admin/interface/app/covers.js` cuts each entry's cover in the page, once, from the thumbnail the backend hands out.

The backend in `interface/admin-software` answers these routes, and adds the `/Software` folder to `GET /api/files` after Machines. Every one of them needs the password. On the Pi the changes to the catalog are kept in `previously-software.json` and the covers in `previously-covers`, both at the card's root. The fetching of covers is not answered yet, so a cover shows only once the card keeps it.

| Route | What it does |
|---|---|
| `GET /api/software` | Lists the catalog, whether each entry's CD image is downloaded, the download running or last run, and the room left for images. |
| `POST /api/software` | Adds or edits an entry. |
| `POST /api/software/remove` | Removes an entry. |
| `POST /api/software/restore` | Restores a shipped entry that was removed. |
| `GET /api/software/cover` | Hands out an entry's cover. |
| `POST /api/software/lookup` | Reads an archive.org address's metadata and answers the entry it describes. |
| `POST /api/software/download` | Starts the download of an entry's CD image into the Discs folder and answers at once. |

A lookup and a download each run on the Pi in a task of their own, so the admin answers other requests meanwhile. One lookup runs at a time, and a second one is answered with 503 until the first is answered. A download is written as `<identifier>.iso.part` in `/disks/discs` on the card, checked against the size and the digest archive.org lists, and only then named `<identifier>.iso`. In the tree its entry then names the image as `/Discs/<identifier>.iso`. The desktop admin reaches no network, so its lookup answers `lookup.unreachable` and its download ends `download.failed`.

## Native backend

The bare-metal admin lives in `interface/admin-*`. Its main areas are:

- `admin-frame`, `admin-http`, and `admin-json`: HTTP connections, requests, responses, streams, and JSON.
- `admin-access` and `admin-crypto`: the initial claim code, passwords, sessions, and password hashing.
- `admin-machine`: machine configurations and saved configurations.
- `admin-software`: the software catalog, its covers, and the Software folder.
- `admin-disks` and `admin-listed-files`: disks, backups, and permitted file downloads and uploads.
- `admin-emulator`: emulator state and screenshots.
- `admin-kernel`: verified kernel upload and installation.
- `admin-board`: board readings and activity streams.

`interface/admin-files` embeds the generated browser files. `interface/admin-test` and `interface/test-api` contain additional endpoints that exist only in test builds.

## Network and security

The admin uses plain HTTP on port 8810, with port 8080 as fallback. There is no TLS. Admin passwords and session cookies therefore cross the local network without encryption and must not be exposed to untrusted networks.

An unclaimed device shows an eight-digit claim code on its screen. That code is required to choose the first password. A card that Raspberry Pi Imager wrote with a password for its user starts claimed with that password, because its first start keeps the hash the Imager made, yescrypt or sha256crypt. Later changes require a valid session. Passwords are stored only as hashes, and one chosen in the admin or the Cockpit as an scrypt hash. Sessions use random 256-bit identifiers, expire after 30 days, and are invalidated when the password changes. Cookies are `HttpOnly` and `SameSite=Strict`.

State-changing requests require a matching origin and host. Downloads and uploads are limited to fixed entries and never accept arbitrary paths. Test endpoints that can control the emulator are excluded from release builds.

Every page the admin serves carries a `Content-Security-Policy` that the browser enforces. The page loads only its own scripts, styles, pictures, fonts, sounds and requests, runs no inline script, submits no form, and cannot be shown inside a frame of another page. It is sent with `Referrer-Policy: no-referrer`, so no request carries the page's address elsewhere.

## Files from the Linux-based sibling project

`admin/previously/`, `admin/packaging/`, `admin/display/`, `admin/tests/`, `image/`, and the top-level `install.sh` belong to the separate Linux-based Previously project. They read the interface from `previously-admin/` as that project does. They are not part of the bare-metal product and must not be used as installation instructions for this repository.

The authoritative build and usage documentation for this repository is in `docs/building-and-testing.md`, `docs/getting-started.md`, and `docs/guide.md`.
