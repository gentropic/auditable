# FreeDOS, for the bootable disks

The 1.44 MB and 360 KB StarStereo disks also start a PC: they carry FreeDOS. Nothing of FreeDOS is in this
repository but its boot sector:

- `BOOTFD.BIN` -- FreeDOS's FAT boot sector, 512 bytes, as FreeDOS 1.3's `SYS` (kernel 2043) wrote it
  (`SYS A: A: BOOTFD.BIN /BOOTONLY /OEM:FD`, 2026-11-30). `release/fat12.mjs` uses its code (bytes 0, 1, 2 and
  0x3E-0x1FD); the BIOS parameter block is each disk's own. GPLv2; its source is `boot/boot.asm` in the kernel
  package's `SOURCE/KERNEL/SOURCES.ZIP`.

The rest -- the kernel (`KERNL86.SYS`, the 8086 build, as `KERNEL.SYS`), and FreeCOM (`COMMAND.COM`) -- `release/release.mjs` takes from the FreeDOS 1.3 packages, fetched from the FreeDOS repository on ibiblio into
`build/freedos/` when missing and checked against the hashes there. Those two packages, unchanged and with their
sources inside, are attached to each StarStereo release beside the disks: that is where the GPL's source is.

| Package | Version | Licence | SHA-256 |
|---|---|---|---|
| kernel.zip | 2043 | GPLv2 | 1efdba830a473891bf4c5c81e1858d86c247a0c2a03f00d69b5f40969c442905 |
| freecom.zip | 0.85a | GPLv2 | 25fef0309e94e87b88b634452b780bd2821fb6d94b0d0e149ad97633ea7d6be7 |

Both go on the disks as the packages have them. (FreeCOM was packed by UPX for a few releases, when one 1.44 MB boot
disk carried all three programs and had no room; since each boot disk carries one program, it goes plain. UPX's
default DOS decompressor also used 286 instructions, which stopped the 360 KB boot disk on an 8086 in
v2026.12.01.3.)
