# interface

What reaches the emulator from outside the machine. It holds `interface/test-api`, the web endpoints a test build offers: a screenshot of the screen, and keys and mouse moves for the NeXT. The admin's modules are `interface/admin-*`; `interface/admin-disks` holds its routes about the disks on the card: the tree of files, the systems, the disk the machine boots, the discs in its drives, and copies of a disk. `interface/admin-listed-files` holds the download and the upload of the files an owner keeps on the card. A request names an entry of a fixed list, never a path, and the list holds neither the password file nor a kernel. `interface/admin-software` holds the software catalog: the entries Previously ships, the changes an owner makes to them, the covers kept for them, and the Software folder of the tree of files for the system the machine boots.

interface builds on core, host and the emulator.
