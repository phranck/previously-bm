# yescrypt

`yescrypt-opt.c`, `yescrypt-platform.c`, `yescrypt-common.c`, `yescrypt.h`, `sha256.c`, `sha256.h`, `sysendian.h`, `insecure_memzero.c` and `insecure_memzero.h` come unchanged from yescrypt 1.1.0 by Alexander Peslyak (Solar Designer), the archive `yescrypt-1.1.0.tar.gz` at `https://www.openwall.com/yescrypt/yescrypt-1.1.0.tar.gz`, whose SHA-256 is `85d0cd7d387a43bed55eb896c84cde0fa35ae5c169706082c94ae4717f66c70c`.

The files are under the BSD 2-clause license, and two of them under shorter terms of the same kind. Their notices are in `card/licenses/yescrypt.txt`.

Previously checks one kind of password line with it: the yescrypt line Raspberry Pi Imager writes into a card's `user-data`. The check is in `interface/admin-crypto/yescrypt.hpp`, which hands yescrypt its working memory, so yescrypt allocates none. A build applies the patch in `patches/yescrypt/` to a copy of `yescrypt-opt.c`, as `patches/README.md` describes, and the files here stay as Openwall has them.
