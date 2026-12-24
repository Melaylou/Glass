# aurora-auralog.ps1 - save Aura's boot log (ACPI table AURL) to C:\aurora-health\auralog\.
#
# Aura copies its console log into memory right before it starts Mu; Mu republishes it as ACPI
# table AURL (aura docs/j316c-auralog-acpi.md). This script reads it with GetSystemFirmwareTable
# and writes <boot-time>.txt (header summary + every line) and <boot-time>.bin (the raw table).
# Read-only apart from that folder.
#
#   -Install   also copy this script to that folder and register the startup task
#              "AuroraAuralog" (SYSTEM), so every later boot is saved without anyone logging in.
#              Undo: schtasks /Delete /TN AuroraAuralog /F
param([switch]$Install)

$ErrorActionPreference = 'Stop'
$Out = 'C:\aurora-health\auralog'
New-Item -ItemType Directory -Path $Out -Force | Out-Null
$Boot = (Get-CimInstance Win32_OperatingSystem).LastBootUpTime.ToUniversalTime()
$Stamp = $Boot.ToString('yyyyMMdd-HHmmss') + 'Z'
$Txt = Join-Path $Out "$Stamp.txt"

try {
    if ($Install) {
        $Self = Join-Path $Out 'aurora-auralog.ps1'
        if ($PSCommandPath -ne $Self) { Copy-Item -LiteralPath $PSCommandPath -Destination $Self -Force }
        $Run = "powershell.exe -NoProfile -ExecutionPolicy Bypass -File `"$Self`""
        schtasks.exe /Create /TN AuroraAuralog /TR $Run /SC ONSTART /RU SYSTEM /RL HIGHEST /DELAY 0000:30 /F | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "schtasks /Create failed with exit code $LASTEXITCODE" }
        "Startup task AuroraAuralog registered (runs $Self)." | Out-Host
    }

    if (Test-Path -LiteralPath $Txt) { "Already saved for this boot: $Txt" | Out-Host; exit 0 }

    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class AurLog {
    [DllImport("kernel32.dll", SetLastError = true)]
    public static extern uint GetSystemFirmwareTable(uint provider, uint id, byte[] buffer, uint size);
}
'@
    $Acpi = [uint32]'0x41435049'   # 'ACPI'
    $Aurl = [uint32]'0x4C525541'   # 'AURL' as GetSystemFirmwareTable expects it
    $Len = [AurLog]::GetSystemFirmwareTable($Acpi, $Aurl, $null, 0)
    if ($Len -eq 0) {
        $Err = [Runtime.InteropServices.Marshal]::GetLastWin32Error()
        "No AURL table this boot (error $Err). Either Aura did not copy its log (no auralog= line, " +
        "or the image predates it) or Mu rejected it." | Set-Content -LiteralPath $Txt -Encoding ASCII
        Get-Content -LiteralPath $Txt | Out-Host
        exit 0
    }
    $Tab = New-Object byte[] $Len
    [void][AurLog]::GetSystemFirmwareTable($Acpi, $Aurl, $Tab, $Len)
    [IO.File]::WriteAllBytes((Join-Path $Out "$Stamp.bin"), $Tab)

    # 36-byte ACPI header, then the 56-byte AURALOG1 header, then the text.
    $H = 36
    $Magic    = [Text.Encoding]::ASCII.GetString($Tab, $H, 8)
    $DataLen  = [BitConverter]::ToUInt32($Tab, $H + 12)
    $Captured = [BitConverter]::ToUInt64($Tab, $H + 16)
    $Flags    = [BitConverter]::ToUInt32($Tab, $H + 36)
    $SelfPa   = [BitConverter]::ToUInt64($Tab, $H + 40)
    $Avail    = [Math]::Min([int64]$DataLen, [int64]$Len - $H - 56)
    $Text     = [Text.Encoding]::UTF8.GetString($Tab, $H + 56, [int]$Avail)
    $Summary = @(
        "# Aura boot log (ACPI AURL), Windows boot $($Boot.ToString('u'))",
        ('# magic {0} table {1} bytes, data {2} bytes, printed {3} bytes in all, flags 0x{4:x} ({5}), copy at 0x{6:x}' -f
            $Magic, $Len, $DataLen, $Captured, $Flags, $(if ($Flags -band 1) { 'WRAPPED: oldest lines lost' } else { 'complete' }), $SelfPa),
        '')
    Set-Content -LiteralPath $Txt -Value ($Summary + $Text) -Encoding UTF8
    "Saved $Txt ($DataLen bytes of log)." | Out-Host
} catch {
    "aurora-auralog failed: $_" | Add-Content -LiteralPath (Join-Path $Out "$Stamp-error.txt")
    "aurora-auralog failed: $_" | Out-Host
    exit 1
}
