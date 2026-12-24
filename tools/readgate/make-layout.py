#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Write the AppleNvme write window for THIS Mac's Windows partition (macOS, read-only).

  python3 tools/readgate/make-layout.py <PARTUUID of the Windows partition> <layout name>

Writes tools/readgate/layouts/<name>.json. Build AppleNvme with
NTASI_APPLE_NVME_WRITE_WINDOW_LAYOUT=<name>: the driver then refuses every write outside that
partition. Run it again, and rebuild the driver, after ANY partition change.

Stops without writing when: the UUID does not name exactly this partition; it is not on the
internal disk; it is not a Microsoft Basic Data partition (so macOS, Recovery and the EFI
partitions can never be the window); it is not aligned to the disk's blocks; or the name is not plain.
"""
import json, pathlib, plistlib, re, subprocess, sys

BASIC_DATA = "EBD0A0A2-B9E5-4433-87C0-68B6B72699C7"


def info(dev):
    r = subprocess.run(["diskutil", "info", "-plist", dev], capture_output=True)
    if r.returncode:
        sys.exit(f"STOP: diskutil does not know {dev}")
    return plistlib.loads(r.stdout)


def main():
    if len(sys.argv) != 3 or not re.fullmatch(r"[0-9A-Fa-f]{8}(-[0-9A-Fa-f]{4}){3}-[0-9A-Fa-f]{12}", sys.argv[1]) \
            or not re.fullmatch(r"[a-z0-9-]+", sys.argv[2]):
        sys.exit(__doc__)
    uuid, name = sys.argv[1].upper(), sys.argv[2]
    p = info(uuid)
    disk = info(p["ParentWholeDisk"])
    if p.get("DiskUUID", "").upper() != uuid:
        sys.exit("STOP: that UUID is not a partition UUID")
    if not p.get("Internal") or not disk.get("Internal"):
        sys.exit("STOP: not on the internal disk")
    if p.get("Content") not in ("Microsoft Basic Data", BASIC_DATA):
        sys.exit(f"STOP: partition type is {p.get('Content')}, not Microsoft Basic Data")
    sector, base, size = disk["DeviceBlockSize"], p["PartitionMapPartitionOffset"], p["Size"]
    if not base or not size or base % sector or size % sector:
        sys.exit("STOP: partition is not aligned to the disk's blocks")
    out = pathlib.Path(__file__).resolve().parent / "layouts" / f"{name}.json"
    out.parent.mkdir(exist_ok=True)
    out.write_text(json.dumps({"sector": sector, "disk_bytes": disk["Size"], "windows_expect_index": 0,
                               "partitions": [{"type": BASIC_DATA, "base": base, "size": size,
                                               "note": p.get("VolumeName") or "Windows"}]}, indent=2) + "\n")
    print(f"{out}\nwindow: {p.get('VolumeName')} ({p['DeviceIdentifier']}), first LBA {base // sector}, "
          f"{size // sector} blocks of {sector}")


if __name__ == "__main__":
    main()
