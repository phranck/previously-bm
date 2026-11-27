# Mozilla's root certificates

`cacert.pem` holds the 118 root certificates of Mozilla's CA program, in PEM, that the Pi's HTTPS client trusts (`boards/raspberry-pi/https/`). `scripts/build/ca_bundle.py` compiles the file into the kernel unchanged.

The file is Homebrew's `ca-certificates` 2026-11-05 (`share/ca-certificates/cacert.pem`). Homebrew's package names curl's extract `https://curl.se/ca/cacert-2026-11-05.pem` as its source, and its file holds the certificates of that extract without curl's leading comment. Its SHA-256 is `737517c3f03de76442482d7d4fd5d81de60da1be75823d878adb08da3c0ef4fe`.

The certificates are under the Mozilla Public License 2.0, whose text is `card/licenses/MPL-2.0.txt`. curl explains the extract at https://curl.se/docs/caextract.html.

A newer bundle replaces the file whole and changes the version and digest here.
