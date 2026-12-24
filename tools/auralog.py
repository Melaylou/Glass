#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""auralog.py - the Aura console log file on a mounted FAT32 partition (aura src/auralog.c).

Aura keeps its console output in RAM. When Windows exits by itself (Shut down, Restart,
the restart after a bugcheck), Aura writes the last 512 KiB into a file that must exist
beforehand, as one contiguous extent, starting with an "AURALOG1" header block. Aura
never creates, grows or moves the file; it only overwrites its blocks in place.

usage (AURALOG_VOL = mount point of the partition, AURALOG_FILE = path on it,
default m1n1/auralog.bin):
  auralog.py init            create the file (empty log)
  auralog.py show [--all]    print the header and the last 80 lines (--all: every line)
  auralog.py save DIR        copy the file to DIR/auralog-<save count>.bin and .txt

Failure modes (handled in this order):
  F1 partition not mounted, or mounted read-only -> exit 2, nothing written.
  F2 init on an existing file that is not an auralog file -> exit 3, untouched.
     An existing auralog file is left as is (init is idempotent; its extent stays).
  F3 the new file is not one contiguous extent (F_LOG2PHYS_EXT shows the first
     contiguous run shorter than the file) -> reported; delete it and init again.
     Aura checks this itself too and writes nothing to a fragmented file.
  F4 show/save on a file with a bad magic, an unknown version or a data length
     beyond the file -> exit 4 with the reason, no guessing.
  F5 show on a file Aura never wrote (save count 0) -> says so.
"""
import ctypes
import fcntl
import os
import struct
import sys

VOL = os.environ.get("AURALOG_VOL", "")
PATH = os.path.join(VOL, os.environ.get("AURALOG_FILE", "m1n1/auralog.bin"))
BLOCK = 4096
FILE_BLOCKS = 1 + 128          # AURALOG_FILE_BLOCKS in aura src/auralog.h
MAGIC = b"AURALOG1"
VERSION = 1
HEADER = struct.Struct("<8sIIQQiI")   # magic version data_len captured save_count guest_ret flags
F_LOG2PHYS_EXT = 65


class Log2Phys(ctypes.Structure):
    _fields_ = [("flags", ctypes.c_uint32), ("contigbytes", ctypes.c_int64),
                ("devoffset", ctypes.c_int64)]


def contiguous_bytes(path):
    """Bytes of the file's first contiguous run, from offset 0 (macOS F_LOG2PHYS_EXT)."""
    libc = ctypes.CDLL(None, use_errno=True)
    fd = os.open(path, os.O_RDONLY)
    try:
        arg = Log2Phys(0, os.path.getsize(path), 0)
        if libc.fcntl(fd, F_LOG2PHYS_EXT, ctypes.byref(arg)) == -1:
            return None, None
        return arg.contigbytes, arg.devoffset
    finally:
        os.close(fd)


def mounted_rw():
    if not VOL or not os.path.ismount(VOL):
        return "set AURALOG_VOL to a mounted partition"
    if not os.access(VOL, os.W_OK):
        return "the partition is not writable"
    return None


def init():
    why = mounted_rw()
    if why:
        print(f"STOP: {why}")
        return 2
    if os.path.exists(PATH):
        with open(PATH, "rb") as f:
            if f.read(8) != MAGIC:
                print(f"STOP: {PATH} exists and is not an auralog file; left untouched")
                return 3
        print(f"{PATH} exists (auralog file); left as is")
    else:
        os.makedirs(os.path.dirname(PATH), exist_ok=True)
        data = MAGIC + bytes(FILE_BLOCKS * BLOCK - len(MAGIC))
        with open(PATH, "wb") as f:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        print(f"created {PATH} ({len(data)} bytes)")
    size = os.path.getsize(PATH)
    contig, devoff = contiguous_bytes(PATH)
    if size != FILE_BLOCKS * BLOCK:
        print(f"FAIL size {size}, expected {FILE_BLOCKS * BLOCK}")
        return 3
    if contig is None:
        print("note: F_LOG2PHYS_EXT unavailable; Aura checks contiguity itself")
    elif contig < size:
        print(f"FAIL not contiguous: first run {contig} of {size} bytes (F3); delete and init again")
        return 3
    else:
        print(f"ok   contiguous, device offset {devoff} (0x{devoff:x})")
    return 0


def parse(raw):
    if len(raw) != FILE_BLOCKS * BLOCK:
        return None, f"file is {len(raw)} bytes, expected {FILE_BLOCKS * BLOCK}"
    magic, version, data_len, captured, save_count, guest_ret, flags = HEADER.unpack_from(raw)
    if magic != MAGIC:
        return None, "bad magic"
    if save_count == 0 and version == 0:
        return None, "Aura has not written this log yet (save count 0)"
    if version != VERSION:
        return None, f"unknown version {version}"
    if data_len > (FILE_BLOCKS - 1) * BLOCK:
        return None, f"data length {data_len} beyond the file"
    text = raw[BLOCK:BLOCK + data_len].decode("ascii", "replace")
    head = dict(save_count=save_count, captured=captured, data_len=data_len,
                guest_ret=guest_ret, wrapped=bool(flags & 1))
    return (head, text), None


def show(all_lines):
    raw = open(PATH, "rb").read()
    res, why = parse(raw)
    if not res:
        print(f"{PATH}: {why}")
        return 4 if why and "not written" not in why else 0
    head, text = res
    print(f"{PATH}: save #{head['save_count']}, guest exit ret={head['guest_ret']}, "
          f"{head['data_len']} of {head['captured']} bytes kept"
          f"{' (oldest dropped)' if head['wrapped'] else ''}")
    lines = text.replace("\r", "").split("\n")
    for line in (lines if all_lines else lines[-80:]):
        print(line)
    return 0


def save(dest):
    raw = open(PATH, "rb").read()
    res, why = parse(raw)
    if not res:
        print(f"STOP: {why}")
        return 4
    head, text = res
    os.makedirs(dest, exist_ok=True)
    base = os.path.join(dest, f"auralog-{head['save_count']}")
    open(base + ".bin", "wb").write(raw)
    open(base + ".txt", "w").write(text)
    print(f"saved {base}.bin and {base}.txt")
    return 0


def main():
    a = sys.argv[1:]
    if a[:1] == ["init"]:
        return init()
    if a[:1] == ["show"]:
        return show("--all" in a)
    if a[:1] == ["save"] and len(a) == 2:
        return save(a[1])
    print(__doc__)
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
