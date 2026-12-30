# The package

**Format 1.** The number stands in `Package/FORMAT` here and in each package. Who makes packages compares it, and the job and `install.sh` refuse any other.

## On the drive

In the folder `pitaya-setup` of a FAT partition, on the drive that macOS is on. Other drives, such as a card in a slot, are not looked at:

| File | What |
|---|---|
| `package.tgz` | the package: a tar archive in the form `ustar`, compressed with gzip. All files belong to root and wheel |
| `SHA256` | its checksum, as `shasum -a 256 package.tgz` prints it |

## In the archive

Everything lies in a folder `package`:

| File | What |
|---|---|
| `FORMAT` | `1` |
| `NAME` | one line that says what it is. It is kept in the mark on the data volume |
| `install.sh` | `Package/install.sh` of this project, unchanged |
| `PLACES` | what to do, see below |
| `SUMS` | the checksum of each file below `files`, as `shasum -a 256` prints it, with paths that begin with `./` |
| `files/` | the files, each at its path on the drive |

## PLACES

One thing to do in each line, in this order. The fields are separated by one tab. Paths are whole paths without `..`.

| Line | What it does |
|---|---|
| `needs` *folder* | ends with an error if the folder is not there. For folders of Apple's that have a protection |
| `folder` *path* [`signed`] | puts a bundle in place of the one that is there, as a whole: `.app`, `.bundle`, `.framework`, `.kext` or `.plugin`. `signed`: its signature has to be valid |
| `file` *path* *mode* | puts one file in its place, with these rights, such as `644`. Missing folders above it are made |
| `setting` *property list* *key* *kind* *value* | sets one key. The list belongs to root afterwards, and everybody can read it. A dot in the key leads into a dictionary. Kind: `bool` (`true` or `false`), `integer` or `string`. The other keys stay |

What names another file comes behind it: launchd's file for a helper behind the helper.

Leave out the signatures of apps that carry a certificate: so early in a start macOS cannot judge certificates, and `signed` would fail. The checksums are always compared.

## Marks

`/private/var/db/.io.xcr.PitayaSetup` has one line of 128 bytes: `<n> started <try>`, `<n> done: <name>` or `<n> failed <try>: <reason>`. *n* is 1, or the number in the device tree (`/chosen`, `pitaya-setup`, 32 bits), or that of the boot argument. When the job is done, macOS's settings have `pitaya-setup-<group>=<n>`, with the first 8 letters of the volume group of this macOS (`/chosen`, `apfs-preboot-uuid`), as there may be another macOS on the machine: a boot loader can then close the folders that System Integrity Protection guards, and a new number opens them again. A system with a finished mark of PiSetup, the name of this project before, is not set up again.
