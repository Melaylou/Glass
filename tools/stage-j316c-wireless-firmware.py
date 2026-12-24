#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Stage the j316c (MacBook Pro 16" M1 Max, BCM4387) wireless firmware package.

Run on macOS on the target Mac itself. Every selector comes from that machine:

  * AppleBCMWLANCore (I/O registry): ChipSet, ModuleInfo (OTP chip/module/vendor/version)
    and RequestedFiles, i.e. the exact .trx/.txcb/.clmb/NVRAM macOS loads;
  * device tree: wlan module-instance, wifi-antenna-sku-info, wifi-calibration-msf, and the
    bluetooth node's taurus calibrations;
  * system_profiler: the Bluetooth firmware version, which names the Bluetooth .bin.

It copies those files from /usr/share/firmware, writes the calibrations, and emits a
schema-2 manifest whose paths are the NT paths the driver opens (default
\\??\\C:\\NTASI\\wireless\\<file>). Apple firmware and per-unit calibration must never enter a
repository, so the output directory may not be inside a git work tree.
Failure modes: drivers/AppleBcmWifi/FAILURE-MODES-J316C-MANIFEST.md.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import pathlib
import plistlib
import re
import shutil
import subprocess
import sys

STORE = pathlib.Path("/usr/share/firmware")
DEVICE_ROOT = "\\??\\C:\\NTASI\\wireless"
MACHINE = {"target": "J316c", "compatible": "apple,j316c", "board_type": "apple,madagascar"}
PCI = {"wifi": "14e4:4433", "bluetooth": "14e4:5f71", "chip": "BCM4387"}
MODULE = "madagascar"


def fail(message: str) -> None:
    print(f"stage-j316c-wireless-firmware: {message}", file=sys.stderr)
    sys.exit(1)


def run(argv: list[str]) -> bytes:
    result = subprocess.run(argv, capture_output=True, check=False)
    if result.returncode != 0:
        fail(f"{' '.join(argv)} failed: {result.stderr.decode(errors='replace').strip()}")
    return result.stdout


def sha256(path: pathlib.Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def find_property(node: object, key: str) -> list[object]:
    found: list[object] = []
    if isinstance(node, dict):
        if key in node:
            found.append(node[key])
        for child in node.get("IORegistryEntryChildren", []):
            found.extend(find_property(child, key))
    elif isinstance(node, list):
        for child in node:
            found.extend(find_property(child, key))
    return found


def one(values: list[object], what: str) -> object:
    unique = []
    for value in values:
        if value not in unique:
            unique.append(value)
    if len(unique) != 1:
        fail(f"expected exactly one {what}, found {len(unique)}")
    return unique[0]


def adt_node(name: str) -> object:
    return plistlib.loads(run(["ioreg", "-a", "-p", "IODeviceTree", "-n", name, "-r"]))


def cstring(value: object) -> str:
    if isinstance(value, bytes):
        return value.split(b"\0", 1)[0].decode("ascii")
    return str(value)


def read_facts() -> dict:
    wlan_core = plistlib.loads(run(["ioreg", "-a", "-r", "-c", "AppleBCMWLANCore"]))
    chipset = one(find_property(wlan_core, "ChipSet"), "AppleBCMWLANCore ChipSet")
    if str(chipset) != "4387":
        fail(f"AppleBCMWLANCore reports ChipSet {chipset}, not 4387")
    module_info = str(one(find_property(wlan_core, "ModuleInfo"), "ModuleInfo"))
    match = re.search(r"chip='s=([A-Z][0-9])'\s+module='M=(\w+)\s+m=([0-9]+\.[0-9]+)\s+V=(\w+)'",
                      module_info)
    if not match:
        fail(f"cannot parse ModuleInfo {module_info!r}")
    revision, module, version, vendor = match.groups()
    requested = one(find_property(wlan_core, "RequestedFiles"), "RequestedFiles")
    if not isinstance(requested, list) or len(requested) != 1 or not isinstance(requested[0], dict):
        fail("RequestedFiles is not a single dictionary")
    requested = requested[0]

    wlan = adt_node("wlan")
    instance = cstring(one(find_property(wlan, "module-instance"), "wlan module-instance"))
    if instance != MODULE:
        fail(f"wlan module-instance is {instance!r}, not {MODULE!r}")
    sku_info = one(find_property(wlan, "wifi-antenna-sku-info"), "wifi-antenna-sku-info")
    if not isinstance(sku_info, bytes) or len(sku_info) < 10:
        fail("wifi-antenna-sku-info is malformed")
    antenna = sku_info[8:].split(b"\0", 1)[0].decode("ascii")
    if not re.fullmatch(r"[A-Za-z0-9]+", antenna):
        fail(f"antenna SKU {antenna!r} is malformed")
    msf = one(find_property(wlan, "wifi-calibration-msf"), "wifi-calibration-msf")

    bluetooth = adt_node("bluetooth")
    taurus = one(find_property(bluetooth, "bluetooth-taurus-calibration"),
                 "bluetooth-taurus-calibration")
    taurus_bf = one(find_property(bluetooth, "bluetooth-taurus-calibration-bf"),
                    "bluetooth-taurus-calibration-bf")
    for blob, what in ((msf, "wifi-calibration-msf"), (taurus, "taurus"), (taurus_bf, "taurus-bf")):
        if not isinstance(blob, bytes) or not blob:
            fail(f"{what} is empty")

    profile = json.loads(run(["system_profiler", "-json", "SPBluetoothDataType"]))
    controller = profile["SPBluetoothDataType"][0].get("controller_properties", {})
    bt_chip = controller.get("controller_chipset", "")
    bt_version = controller.get("controller_firmwareVersion", "")
    if bt_chip != "BCM_4387" or not re.fullmatch(r"[0-9.]+", bt_version):
        fail(f"Bluetooth controller is {bt_chip!r} firmware {bt_version!r}")

    return {
        "revision": revision, "module": module, "version": version, "vendor": vendor,
        "antenna": antenna, "requested": requested,
        "msf": msf, "taurus": taurus, "taurus_bf": taurus_bf, "bt_version": bt_version,
    }


def select_files(facts: dict) -> dict[str, pathlib.Path]:
    family = f"C-4387__s-{facts['revision']}"
    requested = facts["requested"]
    expected = {
        "Firmware": f"{family}/{MODULE}.trx",
        "TxCap": f"{family}/{MODULE}-{facts['antenna']}.txcb",
        "Regulatory": f"{family}/{MODULE}-{facts['antenna']}.clmb",
        "NVRAM": (f"{family}/P-{MODULE}-{facts['antenna']}_M-{facts['module']}"
                  f"_V-{facts['vendor']}__m-{facts['version']}.txt"),
    }
    for key, path in expected.items():
        if requested.get(key) != path:
            fail(f"macOS requested {key}={requested.get(key)!r}, facts imply {path!r}")
    bt_dir = STORE / "bluetooth"
    vendor_name = {"u": "USI", "a": "AMKOR"}.get(facts["vendor"])
    if vendor_name is None:
        fail(f"no proven Bluetooth vendor name for OTP vendor {facts['vendor']!r}")
    # The .bin is the one whose version macOS reports as running; its stepping names the .ptb.
    bins = sorted(bt_dir.glob(f"BCM4387??_{facts['bt_version']}_*Madagascar*_{vendor_name}_*.bin"))
    if len(bins) != 1:
        fail(f"expected one Bluetooth .bin for firmware {facts['bt_version']}, found {len(bins)}")
    facts["bt_stepping"] = bins[0].name[7:9]
    ptbs = sorted(bt_dir.glob(f"BCM4387{facts['bt_stepping']}_*Madagascar*_{vendor_name}_*.ptb"))
    if len(ptbs) != 1:
        fail(f"expected one Bluetooth .ptb, found {len(ptbs)}")
    return {
        "wifi_firmware": STORE / "wifi" / expected["Firmware"],
        "wifi_nvram": STORE / "wifi" / expected["NVRAM"],
        "wifi_clm": STORE / "wifi" / expected["Regulatory"],
        "wifi_txcap": STORE / "wifi" / expected["TxCap"],
        "bluetooth_firmware": bins[0],
        "bluetooth_ptb": ptbs[0],
    }


def inside_git_work_tree(path: pathlib.Path) -> bool:
    for parent in [path, *path.parents]:
        if (parent / ".git").exists():
            return True
    return False


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("output", type=pathlib.Path, help="new directory for the package")
    parser.add_argument("--device-root", default=DEVICE_ROOT,
                        help="NT directory the files will live in on Windows")
    args = parser.parse_args(argv)

    output = args.output.resolve()
    if output.exists():
        fail(f"refusing to overwrite {output}")
    if inside_git_work_tree(output):
        fail(f"{output} is inside a git work tree; firmware must not enter a repository")
    if not args.device_root.startswith("\\??\\"):
        fail("device root must be an NT \\??\\ path")

    facts = read_facts()
    sources = select_files(facts)
    output.mkdir(parents=True)
    files = []
    for role, source in sources.items():
        destination = output / source.name
        shutil.copyfile(source, destination)
        digest = sha256(destination)
        if digest != sha256(source):
            fail(f"copy of {source.name} does not match its source")
        files.append({"role": role, "path": f"{args.device_root}\\{source.name}",
                      "source_name": source.name, "sha256": digest})
    for role, name, blob in (
        ("wifi_calibration_msf", "wifi-calibration-msf.bin", facts["msf"]),
        ("bluetooth_taurus_bf_calibration", "bluetooth-taurus-calibration-bf.bin", facts["taurus_bf"]),
        ("bluetooth_taurus_calibration", "bluetooth-taurus-calibration.bin", facts["taurus"]),
    ):
        destination = output / name
        destination.write_bytes(blob)
        digest = sha256(destination)
        if digest != hashlib.sha256(blob).hexdigest():
            fail(f"{name} did not write back intact")
        files.append({"role": role, "path": f"{args.device_root}\\{name}",
                      "source_name": name, "sha256": digest})

    manifest = {
        "schema_version": 2,
        "machine": MACHINE,
        "pci": PCI,
        "otp": {
            "wifi_chip_revision": facts["revision"],
            "wifi_module": facts["module"],
            "wifi_vendor": facts["vendor"],
            "wifi_version": facts["version"],
            "antenna_sku": facts["antenna"],
            # Stepping from the .bin macOS runs; vendor proven by its _USI_/_AMKOR_ name.
            "bluetooth_stepping": facts["bt_stepping"],
            "bluetooth_vendor": facts["vendor"],
        },
        "firmware_source": {"wifi_family": f"C-4387__s-{facts['revision']}"},
        "files": files,
    }
    (output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    sums = "".join(f"{sha256(p)}  {p.name}\n" for p in sorted(output.iterdir()))
    (output / "SHA256SUMS").write_text(sums, encoding="utf-8")
    print(f"staged {len(files)} files + manifest.json in {output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
