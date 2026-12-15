# Operating the Cockpit from a release build

The session-protected UTCP manual at `/utcp` and OpenAPI document at
`/openapi.json` expose the same two operations. The Cockpit's UTCP switch
must be on. Use the existing admin session cookie and the admin's HTTP
origin for POST. Keep the cookie out of arguments, output and logs.

## CM4 acceptance

Build the checked-out commit with `make pi4 PRVSLY_TEST_API=0`. After the
CM4 starts that release, supply the existing cookie value alone through
`PRVSLY_ADMIN_SESSION` in the protected environment of the command.
Use the CM4's name on the trusted rig network. Both `nextcm4.local` and
`nextcm4.fritz.box` share the next4 reservation.

```sh
python3 tests/pi/pilock.py run --who cockpit-previews --host next4 -- \
  python3 tests/pi/cockpit_previews.py nextcm4.local \
  --commit "$(python3 scripts/build/version.py --commit)"
```

For a rig with a different provisioned hostname, import
`cockpit_previews.verify(request, commit)` from `tests/pi` under the rig's
own lease-bound transport. The callback receives `request(path)` for GET
or `request(path, body)` for POST with a dictionary. It must bind the
approved device, name, live next4 lease, cookie and same-page Origin,
refuse redirects, require HTTP 200 and return decoded JSON. Keep the
standalone command's hostname allowlist unchanged.

The client checks the lease on each request, resolves the UTCP templates
and checks the reported CM4 model, release build, commit, closed menu and
available eMMC before opening F12. It selects FAT32, one NeXT disk and
multiple NeXT disks. It can reduce the proposed disk size to fit. For each
offer it checks the partition size, remaining MiB, target mask, initial
Cancel focus and unchanged proposal after cancellation. It compares the
mounted storage readings and pending confirmation on every step, then
compares the boot identity and guest drives after closing. The JSON report
contains only numeric readings and the expected commit. This checks live
Cockpit state and the boot inspection, without reading raw sectors or
allocating space.

An error stops the sequence. Inspect the current state before continuing.
If a client disconnects the local controls remain active. A local opening
or a local change gives the local operator exclusive control until F12
closes. A remote operator may cancel a remote preview on a fresh revision.

## Commands

* `get_cockpit` uses `GET /api/cockpit`. It returns `open`, `remote`,
  `revision`, `pending`, `applied`, `selection`, `panel`, `focus`, `dialog`,
  enabled panel `controls`, allowed remote `actions`, `storage` and `preview`.
  Labels omit typed contents. Storage uses whole MiB. Boot space includes
  the leading gap. Bit zero of a target mask represents SCSI ID zero.
* `operate_cockpit` uses `POST /api/cockpit/action`. The UTCP input
  `{"body":{"revision":2,"action":"open"}}` sends the inner object as JSON.
  Replace 2 with the current revision. HTTP 200 acknowledges queuing only.
  Wait for the next revision with `pending=false` and `applied` equal to
  the submitted revision. Stop on any other transition. No action may
  overlap a pending command. A stale or unavailable command returns 409,
  invalid input returns 400 and a missing session, foreign POST origin
  or disabled UTCP returns 403.

Use `open` and `close` for F12, `menu` to return focus to the menu,
`next` and `previous` to move focus, `confirm` to open a selected panel
and `cancel` to dismiss a dialog or panel. The shortcut `emmc` selects
the visible eMMC entry. Choose `images`, `single` or `multiple`, then
`smaller`, `larger`, `fewer` or `more` where offered. Only `preview`
opens the allocation question. Its sole remote action is `cancel`.
Create and interrupted recovery require explicit local confirmation.

## Offline regression tests

```sh
make -f scripts/build/host_tests.mk \
  run/build/host/interface/f12/front/cockpit_control_test \
  run/build/host/interface/f12/front/emmc_panel_test \
  run/build/host/interface/f12/menu_input_test \
  run/build/host/interface/admin-utcp/catalog_routes_test \
  python/tests/pi/cockpit_previews_test.py
```
