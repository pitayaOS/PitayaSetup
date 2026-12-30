# PitayaSetup

Sets up a newly installed macOS before anybody sees it. A small kernel extension (C++, IOKit) starts a job on the first start of the system, before the login window or Apple's setup assistant are drawn. The job installs what a package on the drive brings: bundles, apps, helpers and settings.

It is for macOS on machines that Apple does not make, where a system fresh from Apple's installer lacks the files for the machine, such as those of its graphics driver. Nothing in it belongs to one machine: the package says what goes where. [Format.md](Format.md) describes it.

- Each file is copied beside its place, compared with a checksum, and only then takes its place. A power cut leaves the old state or the new one.
- The sealed system volume is not touched.
- If the job fails, the machine tries again on the next two starts, and then macOS goes on without the package.
- Once it has succeeded, it does nothing any more.

## Using it

1. Put `PitayaSetup.kext` into the kernel collection that the machine starts from, with Apple's `com.apple.filesystems.msdosfs`.
2. Put the package and its checksum into the folder `pitaya-setup` of a FAT partition on the drive.

To install another package later, give the job a higher number in the device tree (`/chosen`, `pitaya-setup`, 32 bits): each number runs once. For developers the boot argument `pitaya_setup=<n>` does the same, and `pitaya_setup=0` switches it off.

## Security

The job runs as root, and the package is only compared with a checksum that lies beside it: that finds damage, not a forgery. Whoever can write to that partition before the job runs decides what is installed. Do not start from a drive that somebody else has prepared unless you trust them with everything on the machine.

## Building

Open `PitayaSetup.xcodeproj` in Xcode, or:

```sh
xcodebuild -project PitayaSetup.xcodeproj -scheme PitayaSetup -configuration Release -derivedDataPath build/xcode build
```

`Tests/run.sh` runs the tests on a Mac.

## License

Apache-2.0, see [LICENSE](LICENSE). macOS is a trademark of Apple Inc. This project is not affiliated with or endorsed by Apple Inc.
