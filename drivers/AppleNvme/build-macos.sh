#!/bin/zsh
# SPDX-License-Identifier: MIT
set -euo pipefail

driver=${0:A:h}
project_dir=${driver:h:h}
asahi_root=${AURORA_ASAHI_WORKSPACE:?set AURORA_ASAHI_WORKSPACE to the toolchain workspace}
wdk=${WDK_ROOT:-$asahi_root/build/deps/wdk-arm64-26100.6584/package/c}
sdk=${SDK_ROOT:-$asahi_root/build/deps/windows-sdk-cpp-26100.6584/package/c}
compiler=${CLANG_CL:-/opt/homebrew/opt/llvm/bin/clang-cl}
linker=${LINKER:-/opt/homebrew/bin/lld-link}
readobj=${LLVM_READOBJ:-/opt/homebrew/opt/llvm/bin/llvm-readobj}
out=${OUT_DIR:-$project_dir/build/apple-nvme}
readonly_validation=${NTASI_APPLE_NVME_READONLY_VALIDATION:-0}
internal_boot=${NTASI_APPLE_NVME_INTERNAL_BOOT:-0}
write_window_layout=${NTASI_APPLE_NVME_WRITE_WINDOW_LAYOUT:-}
shim=$out/wdk-clang-include
wdk_include=$wdk/Include/10.0.26100.0
sdk_include=$sdk/Include/10.0.26100.0
wdk_lib=$wdk/Lib/10.0.26100.0/km/ARM64

for required in "$compiler" "$linker" "$readobj" \
    "$wdk_include/km/storport.h" \
    "$wdk_lib/storport.lib"; do
    [[ -e $required ]] || { print -u2 "missing dependency: $required"; exit 2; }
done

[[ $readonly_validation == [01] && $internal_boot == [01] ]] || {
    print -u2 'NTASI_APPLE_NVME_READONLY_VALIDATION and NTASI_APPLE_NVME_INTERNAL_BOOT must be 0 or 1'
    exit 2
}
if (( readonly_validation && internal_boot )); then
    print -u2 'read-only validation and internal-boot are mutually exclusive'
    exit 2
fi
fence_desc=''
if (( ! readonly_validation )); then
    if [[ -z $write_window_layout ]]; then
        print -u2 'N1: NTASI_APPLE_NVME_WRITE_WINDOW_LAYOUT is required for writable AppleNvme builds (refusing unfenced build)'
        exit 2
    fi
    layout_json=$project_dir/tools/readgate/layouts/$write_window_layout.json
    [[ -f $layout_json ]] || { print -u2 "no layout $layout_json"; exit 2; }
    fence_desc=$(python3 -I - "$layout_json" <<'PY'
import json, sys
lay = json.load(open(sys.argv[1]))
sec = lay["sector"]
# "window": the layout's partitions the window spans (make-layout.py --boot); default: Windows alone.
idx = lay.get("window", [lay["windows_expect_index"]])
assert lay["windows_expect_index"] in idx, "the window must hold the Windows partition"
sel = [lay["partitions"][i] for i in idx]
for p in sel:
    assert p["base"] % sec == 0 and p["size"] % sec == 0, "not sector aligned"
    assert p["type"].upper() == "EBD0A0A2-B9E5-4433-87C0-68B6B72699C7", "window is not a basic-data partition"
for a, b in zip(sel, sel[1:]):
    assert a["base"] + a["size"] == b["base"], "the window's partitions are not adjacent"
print(sel[0]["base"] // sec, sum(p["size"] for p in sel) // sec, sec, "+".join(p["note"] for p in sel))
PY
) || { print -u2 'could not derive the write window'; exit 2; }
    read -r fence_first fence_count fence_bs fence_note <<< "$fence_desc"
elif [[ -n $write_window_layout ]]; then
    print -u2 'a write window and read-only validation are mutually exclusive'
    exit 2
fi
# The same three packages tools/internal/driver/build-apple-nvme-macos.sh
# stamps: only internal-boot makes AppleNvmeSart3 boot-start.
readonly_parameter=''
sart3_start_type=3
build_mode=standard
if (( readonly_validation )); then
    readonly_parameter=';readonly=1'
    build_mode=readonly-validation
elif (( internal_boot )); then
    sart3_start_type=0
    build_mode=internal-boot
fi

mkdir -p "$out" "$shim"
cp "$wdk_include/km/wdm.h" "$shim/wdm.h"
sed -i '' 's/\&##_variable/\&_variable/' "$shim/wdm.h"

typeset -a includes flags sources objects
includes=(
    /I "$shim"
    /I "$wdk_include/km/crt" /I "$wdk_include/km" /I "$wdk_include/shared"
    /I "$sdk_include/shared" /I "$sdk_include/ucrt" /I "$driver"
)
flags=(
    --target=aarch64-pc-windows-msvc /nologo /c /O2 /W4 /WX /kernel /GS-
    /guard:cf /Zl /clang:-Wno-unknown-pragmas
    /clang:-Wno-ignored-attributes /clang:-Wno-nonportable-include-path
    /clang:-Wno-ignored-pragma-intrinsic /clang:-Wno-pragma-pack
    /clang:-Wno-microsoft-enum-forward-reference /clang:-Wno-visibility
    /clang:-Wno-deprecated-declarations /clang:-Wno-microsoft-anon-tag
    /clang:-Wno-unused-but-set-variable /clang:-Wno-switch
    /clang:-Wno-extra-tokens /clang:-Wno-static-in-inline
    /D_ARM64_ /DARM64 /D_WIN64 /D_KERNEL_MODE
    /DNTASI_APPLE_NVME_REQUIRE_READ_ONLY=$readonly_validation
    /DAPPLE_NVME_ENABLE_DIAGNOSTICS=0
    /DNTDDI_VERSION=0x0A000010 /D_WIN32_WINNT=0x0A00
)
if [[ -n $fence_desc ]]; then
    flags+=(/DNTASI_APPLE_NVME_WRITE_WINDOW_FIRST_LBA=${fence_first}ull
            /DNTASI_APPLE_NVME_WRITE_WINDOW_BLOCK_COUNT=${fence_count}ull
            /DNTASI_APPLE_NVME_WRITE_WINDOW_BLOCK_SIZE=${fence_bs}ull)
    build_mode=$build_mode+write-window
fi
sources=(
    "$driver/AppleNvmeCore.c"
    "$driver/AppleNvmePrpCore.c"
    "$driver/AppleNvmeScsiPolicyCore.c"
    "$driver/AppleNvmeHibernateCore.c"
    "$driver/AppleNvmeControllerCore.c"
    "$driver/AppleNvmeBlockCore.c"
    "$driver/../AppleDart/AppleSartCore.c"
    "$driver/../AppleDart/AppleSartRuntimeCore.c"
    "$driver/../AppleRtkit/AppleAscCore.c"
    "$driver/../AppleRtkit/AppleRtkitCore.c"
    "$driver/../AppleRtkit/AppleRtkitRuntimeCore.c"
    "$driver/AppleNvme.c"
)
objects=()
for source in $sources; do
    object=$out/${source:t:r}.obj
    "$compiler" $flags $includes "/Fo$object" -- "$source"
    objects+=("$object")
done

"$linker" /driver /machine:arm64 /subsystem:native,10.0 /osversion:10.0 \
    /stack:0x40000 /guard:cf /nodefaultlib /tsaware:no \
    /merge:memcmp_=.text /merge:memcpy_=.text /merge:memmove_=.text \
    /merge:memset_=.text /section:.text,ERP /section:.rdata,RP \
    /section:.data,RWP /section:.pdata,RP /entry:GsDriverEntry \
    /debug:full /timestamp:0 "/out:$out/AppleNvme.sys" \
    "/pdb:$out/AppleNvme.pdb" $objects \
    "$wdk_lib/storport.lib" "$wdk_lib/ntoskrnl.lib" "$wdk_lib/hal.lib" \
    "$wdk_lib/libcntpr.lib" "$wdk_lib/bufferoverflowfastfailk.lib"

sed -e 's/\$ARCH\$/arm64/g' \
    -e "s/\\\$READONLY_PARAMETER\\\$/$readonly_parameter/g" \
    -e "s/\\\$SART3_START_TYPE\\\$/$sart3_start_type/g" \
    "$driver/AppleNvme.inx" > "$out/AppleNvme.inf"
if grep -qE '\$[A-Za-z][A-Za-z0-9_]*\$' "$out/AppleNvme.inf"; then
    print -u2 "AppleNvme.inf contains unresolved stamp variables"
    exit 3
fi
{
    print 'schema=1'
    print "mode=$build_mode"
    print "require_read_only=$readonly_validation"
    print "binary_marker=NTASI_APPLE_NVME_READONLY_REQUIRED=$readonly_validation"
    if (( internal_boot )); then
        print 'internal_boot=1'
        print 'sart3_start_type=0'
    fi
    if [[ -n $fence_desc ]]; then
        print "write_window_layout=$write_window_layout"
        print "write_window_partition=$fence_note"
        print "write_window_first_lba=$fence_first"
        print "write_window_block_count=$fence_count"
        print "write_window_block_size=$fence_bs"
    fi
} > "$out/BUILD-MODE.txt"
python3 -I - "$out/AppleNvme.sys" "${fence_first:-}" "${fence_count:-}" "${fence_bs:-}" <<'PY' || exit 3
import struct, sys
data = open(sys.argv[1], "rb").read()
magic = b"AURFENCE"
n = data.count(magic)
if sys.argv[2] == "":
    if n:
        sys.exit("AppleNvme.sys carries a write fence but none was requested")
    sys.exit(0)
want = magic + struct.pack("<QQQ", *(int(v) for v in sys.argv[2:5]))
if n != 1 or data.count(want) != 1:
    sys.exit(f"write fence not found intact in AppleNvme.sys (magic x{n})")
print("write fence verified in AppleNvme.sys:", *sys.argv[2:5])
PY
headers=$("$readobj" --file-headers --coff-imports "$out/AppleNvme.sys")
[[ $headers == *IMAGE_FILE_MACHINE_ARM64* &&
   $headers == *"Name: storport.sys"* ]] || {
    print -u2 "AppleNvme architecture or storport import is invalid"
    exit 3
}
shasum -a 256 "$out/AppleNvme.sys" "$out/AppleNvme.pdb" \
    "$out/AppleNvme.inf" "$out/BUILD-MODE.txt" > "$out/SHA256SUMS.txt"
print "AppleNvme ARM64 package built at $out"
cat "$out/SHA256SUMS.txt"
