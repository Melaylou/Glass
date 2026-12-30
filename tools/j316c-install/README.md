# Windows on the internal SSD of a J316c: two-partition write window and install script

**Experimental. This version of the script has never been run.** It is a cleaned-up rewrite of the
scripts that installed Windows on one J316c on 8 December 2026 with an older AppleNvme and a macOS 13.5 stub.
AppleNvme on this branch (0.25.0.1) is built and host-tested only; it has never run on our Mac.

**`install.cmd install` formats a partition.** Read it before you run it. Have a full backup and a
second Mac for a DFU restore. Never touch the macOS and Recovery partitions.

## Known problems of the driver on this branch

- Glass#178: when a drain times out, the driver can report writes as done that the SSD has not finished.
  Not fixed here. Do not keep data on this Windows that exists nowhere else.
- Failed start (read in the code, never seen by us): the clean-up revokes the driver's SART grants even
  when the SSD coprocessor is still running (`AppleNvme.c`, end of `StartHardware`). `StopHardware`
  checks first, this path does not. After a failed start, power the Mac off; do not retry in the same session.

## Layout

Two adjacent Microsoft Basic Data partitions on the internal disk, in this order:

1. FAT32, holds the boot files and the BCD (the partition Windows is started from)
2. the Windows partition. Give it a label of its own (letters, digits, `-`, `_`; 11 characters at most).

Windows Setup writes the BCD on the first one while it finishes, so a window over the second alone
makes Setup fail with "Windows could not update the computer's boot configuration".

## Steps

1. macOS. Rebuild after **any** partition change:

   ```bash
   python3 tools/readgate/make-layout.py <PARTUUID of Windows> mymac --boot <PARTUUID of FAT32>
   NTASI_APPLE_NVME_INTERNAL_BOOT=1 NTASI_APPLE_NVME_WRITE_WINDOW_LAYOUT=mymac \
     zsh tools/internal/driver/build-apple-nvme-macos.sh
   ```

   Compare the printed blocks with your partition table. Sign the package with your own test certificate.
2. On the USB stick, in one folder: `install.cmd`, `unattend.xml`, `settings.cmd` (copy
   `settings.example.cmd`), `layout.cmd` (copy `tools/readgate/layouts/mymac.cmd`), your own Windows image,
   `bcd-work\bcd` (a copy of the BCD on the FAT32 partition, with only the WinPE entry in it), and
   `drivers\` with `AicHal`, `AppleNvme` (with its `BUILD-MODE.txt`), and if you have them
   `AppleSpi3Diag`, `AppleDart`, `AppleKbdBacklight`. The `.cmd` files must keep CRLF line ends.
3. Back up every file of the FAT32 partition to macOS.
4. WinPE: `install.cmd check`. It loads the driver and looks for the partitions. It formats and installs nothing.
5. WinPE: `install.cmd install`. It asks you to type `ERASE <label>`.
6. macOS: check that the partition table is unchanged, then copy `bcd-work\bcd.new` over the BCD on the
   FAT32 partition. To undo: put your backup of that file back.

`layout.cmd` and `layouts/*.json` describe one Mac. Do not use or share someone else's.

## What the script changes besides the image and drivers

- Hibernation off, Windows Update off, setup without an online account. BCD entry: test signing on,
  integrity checks off, recovery off.
- `Specialize.xml`: the two *online* `SpBcd` lines are removed. They open the BCD on the EFI partition,
  which the write window protects, and Setup stops there.
- The BCD copy is marked as a system store (`System` and `TreatAsSystem` = 1). Without it Setup stops at
  `ModifyBootEntries`. In our install the second value reached only the store's log file, so this version
  saves the store to a new file (`bcd.new`) and checks that file alone.
- Later, BCD writes from Windows may be refused; boot files are changed from macOS.

## Failure cases (written before the script)

| Case | Result |
|---|---|
| `layout.cmd`, `settings.cmd`, image, driver or BCD copy missing | stop before the driver is loaded |
| Driver built for another window, read-only, or not for internal boot | `install` stops before the driver is loaded |
| Driver does not load | stop |
| No disk, or more than one, has both partitions at the exact positions with the right type | stop |
| Letter W: in use; label differs; partition already holds a Windows folder | stop, nothing formatted |
| Wrong confirmation text | stop, nothing formatted |
| Wrong image index or name; BCD copy has another entry | stop before the format |
| Image, driver, registry or `Specialize.xml` step fails | stop, no `bcd.new`; FAT32 partition untouched |
| Marks missing in the saved `bcd.new` | file deleted, stop |
| WinPE in another language than English | partitions not recognised, stop |
| Repeat run after success | stop at the Windows folder check |

Not covered: a wrong `BUILD-MODE.txt` next to the wrong `.sys`, power loss, faults of the SSD driver itself.
