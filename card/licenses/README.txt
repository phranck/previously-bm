Licenses
========

Previously is free software under the GNU General Public License version 3, whose text is LICENSE.txt in the card's root. The kernels on this card also hold software by others. Each one's license or notice is in this folder:

  previous.txt           Previous, the NeXT emulator inside the kernels, under the GPL version 2 or later, with the notice of SoftFloat, which its floating point emulation is derived from.
  slirp.txt              SLiRP, which gives the NeXT its network, and Previous's network servers, under BSD and MIT licenses.
  zlib.txt               zlib, which reads zipped and gzipped disk images, under the zlib license.
  mame-i860.txt          MAME's i860 decoder by Jason Eckhardt, which the NeXTdimension's processor runs on, under the BSD 3-clause license.
  lzma-sdk.txt           The LZMA SDK's decoder by Igor Pavlov, which unpacks the disk systems' 7z archives, in the public domain.
  yescrypt.txt           yescrypt by Alexander Peslyak, which checks an admin password set in Raspberry Pi Imager, under the BSD 2-clause license.
  stb_truetype.txt       stb_truetype, which draws the Cockpit's text, under the MIT license or in the public domain.
  GUST-FONT-LICENSE.txt  TeX Gyre Heros, the typeface of the Cockpit, under the GUST Font License.
  newlib.txt             newlib, the C and math library the kernels are linked with.
  libgloss.txt           libgloss, which ties newlib to the machine it runs on.
  GCC-Runtime.txt        The GCC runtime the kernels are linked with, from the Arm GNU Toolchain 15.2.rel1, with the GCC Runtime Library Exception 3.1.
  GPL-2.0.txt            The GNU General Public License version 2, which Previous is under.
  mbedtls.txt            Mbed TLS, which secures the admin's connections to the hosts it fetches disk systems and software from, under the Apache License 2.0 or the GPL version 2 or later.
  MPL-2.0.txt            The Mozilla Public License 2.0, which Mozilla's root certificates are under. The kernels trust them for those connections; their source is third_party/ca-certificates/cacert.pem in Previously's source, as curl publishes it at https://curl.se/docs/caextract.html.

The Raspberry Pi's firmware and the Wi-Fi firmware come with licenses of their own: LICENCE.broadcom and COPYING.linux in the card's root, and the files in the firmware folder.

docs/acknowledgments.md in Previously's source lists all the software Previously holds.
