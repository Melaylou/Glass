#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Write the AppleNvme write window for THIS Mac's Windows partition (macOS, read-only).

  python3 tools/readgate/make-layout.py <PARTUUID of the Windows partition> <layout name>
      [--boot <PARTUUID of the FAT32 partition right before it>]

Writes tools/readgate/layouts/<name>.json. With --boot the window covers both partitions, and
layouts/<name>.cmd is written too, for tools/j316c-install. Build AppleNvme with
NTASI_APPLE_NVME_WRITE_WINDOW_LAYOUT=<name>: the driver then refuses every write outside the
window. Run it again, and rebuild the driver, after ANY partition change.

Stops without writing when: the UUID does not name exactly this partition; it is not on the
internal disk; it is not a Microsoft Basic Data partition (so macOS, Recovery and the EFI
partitions can never be the window); it is not aligned to the disk's blocks; the name is not plain; or, with
--boot, the FAT32 partition does not end exactly where the Windows partition starts.
"""
import json, pathlib, plistlib, re, subprocess, sys

BASIC_DATA = "EBD0A0A2-B9E5-4433-87C0-68B6B72699C7"


def info(dev):
    r = subprocess.run(["diskutil", "info", "-plist", dev], capture_output=True)
    if r.returncode:
        sys.exit(f"STOP: diskutil does not know {dev}")
    return plistlib.loads(r.stdout)


def partition(uuid):
    """(plist, whole-disk plist) of a Basic Data partition on the internal disk, or stop."""
    p = info(uuid)
    if p.get("DiskUUID", "").upper() != uuid:
        sys.exit("STOP: that UUID is not a partition UUID")
    disk = info(p["ParentWholeDisk"])
    if not p.get("Internal") or not disk.get("Internal"):
        sys.exit("STOP: not on the internal disk")
    if p.get("Content") not in ("Microsoft Basic Data", BASIC_DATA):
        sys.exit(f"STOP: partition type is {p.get('Content')}, not Microsoft Basic Data")
    sector, base, size = disk["DeviceBlockSize"], p["PartitionMapPartitionOffset"], p["Size"]
    if not base or not size or base % sector or size % sector:
        sys.exit("STOP: partition is not aligned to the disk's blocks")
    return p, disk


def main():
    uuid = r"[0-9A-Fa-f]{8}(-[0-9A-Fa-f]{4}){3}-[0-9A-Fa-f]{12}"
    a = sys.argv[1:]
    if len(a) not in (2, 4) or not re.fullmatch(uuid, a[0]) or not re.fullmatch(r"[a-z0-9-]+", a[1]) \
            or (len(a) == 4 and (a[2] != "--boot" or not re.fullmatch(uuid, a[3]))):
        sys.exit(__doc__)
    win, disk = partition(a[0].upper())
    parts = [win]
    if len(a) == 4:
        boot, other = partition(a[3].upper())
        if other["DeviceIdentifier"] != disk["DeviceIdentifier"]:
            sys.exit("STOP: the two partitions are not on the same disk")
        if boot.get("FilesystemType") != "msdos":
            sys.exit("STOP: the --boot partition is not FAT32")
        if boot["PartitionMapPartitionOffset"] + boot["Size"] != win["PartitionMapPartitionOffset"]:
            sys.exit("STOP: the --boot partition does not end where the Windows partition starts")
        if not re.fullmatch(r"[A-Za-z0-9_-]{1,11}", win.get("VolumeName") or ""):
            sys.exit("STOP: give the Windows partition a label of 1 to 11 letters, digits, - or _")
        parts = [boot, win]
    sector = disk["DeviceBlockSize"]
    base = parts[0]["PartitionMapPartitionOffset"]
    size = sum(p["Size"] for p in parts)
    out = pathlib.Path(__file__).resolve().parent / "layouts" / f"{a[1]}.json"
    out.parent.mkdir(exist_ok=True)
    out.write_text(json.dumps({"sector": sector, "disk_bytes": disk["Size"], "windows_expect_index": len(parts) - 1,
                               "window": list(range(len(parts))),
                               "partitions": [{"type": BASIC_DATA, "base": p["PartitionMapPartitionOffset"],
                                               "size": p["Size"], "note": p.get("VolumeName") or "Windows"}
                                              for p in parts]}, indent=2) + "\n")
    if len(parts) == 2:
        out.with_suffix(".cmd").write_bytes("".join(f'set "{k}={v}"\r\n' for k, v in (
            ("BOOT_OFFSET", base), ("WIN_OFFSET", win["PartitionMapPartitionOffset"]), ("WIN_LABEL", win["VolumeName"]),
            ("FENCE_FIRST", base // sector), ("FENCE_COUNT", size // sector))).encode())
    print(f"{out}\nwindow: {' + '.join(str(p.get('VolumeName')) + ' (' + p['DeviceIdentifier'] + ')' for p in parts)}, "
          f"first LBA {base // sector}, {size // sector} blocks of {sector}")


if __name__ == "__main__":
    main()
