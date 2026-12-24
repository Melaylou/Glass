# SPDX-License-Identifier: MIT
#
# One-boot / persistent arming and disarming script for AppleAgxWddm272
# (ACPI\AURA6001, j316c).
#
# Run as Administrator AFTER staging/installing AppleAgxWddm272.inf and BEFORE
# restarting into the 27.2 stub. Because AppleAgxWddm272.inf ships unarmed (H2),
# installing the INF cannot consume the arm during pnputil.
#
# Modes:
#   DisplayOnly  (B3a): arms AgxwUnifiedArm ('J13U') + Parameters\DcpSessionArm ('D13I')
#                       for ONE boot. Clears AgxwFirstDraw*, Persist, 120Hz, and HDR.
#                       Note: GPU firmware still boots (stage 5); GPU submits stay refused.
#   GpuOneBoot   (B3b): DisplayOnly + AgxwFirstDrawLift, AgxwFirstDrawUmd,
#                       AgxwFirstDrawAll, AgxwFirstDrawPresent ('J13F') for ONE boot.
#                       Clears J316cEnable120Hz and J316cEnableHdr unless switches given.
#   Persistent   (B4+): GpuOneBoot + AgxwUnifiedPersist=1 + Parameters\DcpSessionPersist=1.
#                       Clears J316cEnable120Hz and J316cEnableHdr unless switches given.
#   Disarm            : Removes both arms, both persist values, all four first-draw
#                       values, and 120Hz/HDR switches. Works from either stub (including
#                       13.5 while ACPI\AURA6001 is absent) via the static Class key.
#   VerifyOnly        : Checks live registry values against -ExpectMode (and optional
#                       -Enable120Hz / -EnableHdr) and exits non-zero on ANY mismatch.

param(
    [Parameter(Mandatory = $true)]
    [ValidateSet("DisplayOnly", "GpuOneBoot", "Persistent", "Disarm", "VerifyOnly")]
    [string]$Mode,
    [ValidateSet("Unarmed", "DisplayOnly", "GpuOneBoot", "Persistent")]
    [string]$ExpectMode,
    [switch]$Enable120Hz,
    [switch]$EnableHdr
)

$ErrorActionPreference = "Stop"

# Canonical arm/lift constants (verified by AppleAgxWddm272ArmContractTest.c)
$AGXW_UNIFIED_ARM        = 0x4a313355  # 'J13U' (core/agxw_unified_admission.h)
$DCP_SESSION_ARM_GATE8   = 0x44313349  # 'D13I' (gate 8: tear-free double-buffered panel owner)
$AGXW_FIRST_DRAW_LIFT    = 0x4631334a  # 'J13F' (km/AppleAgxWddm.h, umd/compat/tritonFdGate.h)

$classKey = "HKLM:\SYSTEM\CurrentControlSet\Control\Class\{4d36e968-e325-11ce-bfc1-08002be10318}"
$matchedKeys = @()
foreach ($sub in Get-ChildItem -Path $classKey -ErrorAction SilentlyContinue) {
    if ($sub.PSChildName -notmatch '^\d{4}$') { continue }
    $props = Get-ItemProperty -LiteralPath $sub.PSPath -ErrorAction SilentlyContinue
    if (($props.MatchingDeviceId -eq "acpi\aura6001") -or (($props.ProviderName -eq "Aurora Silicon") -and ($props.DriverDesc -like "*27.2*"))) {
        $matchedKeys += $sub.PSPath
    }
}
if ($matchedKeys.Count -eq 0) {
    throw "ACPI\AURA6001 (AppleAgxWddm272) driver key not found under $classKey. Stage/install AppleAgxWddm272.inf first."
}
if ($matchedKeys.Count -gt 1) {
    throw ("Refusing to proceed: found {0} matching AppleAgxWddm272 driver keys ({1}). Clean up duplicate entries first." -f $matchedKeys.Count, ($matchedKeys -join ", "))
}
$driverKey = $matchedKeys[0]
$paramsKey = Join-Path $driverKey "Parameters"

function Get-DwordOrNull([string]$Path, [string]$Name) {
    try {
        return [uint32](Get-ItemPropertyValue -LiteralPath $Path -Name $Name -ErrorAction Stop)
    } catch {
        return $null
    }
}

function Show-State {
    Write-Host "DriverKey : $driverKey"
    Write-Host "ParamsKey : $paramsKey"
    $rows = @(
        @("AgxwStartMode",                (Get-DwordOrNull $driverKey "AgxwStartMode")),
        @("AgxwUnifiedArm",               (Get-DwordOrNull $driverKey "AgxwUnifiedArm")),
        @("AgxwUnifiedPersist",           (Get-DwordOrNull $driverKey "AgxwUnifiedPersist")),
        @("Parameters\DcpSessionArm",     (Get-DwordOrNull $paramsKey "DcpSessionArm")),
        @("Parameters\DcpSessionPersist", (Get-DwordOrNull $paramsKey "DcpSessionPersist")),
        @("AgxwFirstDrawLift",            (Get-DwordOrNull $driverKey "AgxwFirstDrawLift")),
        @("AgxwFirstDrawUmd",             (Get-DwordOrNull $driverKey "AgxwFirstDrawUmd")),
        @("AgxwFirstDrawAll",             (Get-DwordOrNull $driverKey "AgxwFirstDrawAll")),
        @("AgxwFirstDrawPresent",         (Get-DwordOrNull $driverKey "AgxwFirstDrawPresent")),
        @("J316cEnable120Hz",             (Get-DwordOrNull $driverKey "J316cEnable120Hz")),
        @("J316cEnableHdr",               (Get-DwordOrNull $driverKey "J316cEnableHdr"))
    )
    foreach ($r in $rows) {
        $val = if ($null -eq $r[1]) { "<absent>" } else { ("0x{0:X8}" -f $r[1]) }
        Write-Host ("  {0,-30} = {1}" -f $r[0], $val)
    }
}

function Assert-ExpectedState([string]$Expected, [bool]$Want120, [bool]$WantHdr) {
    $errors = @()
    function Check-Val([string]$Label, $Actual, $Want) {
        if ($Actual -ne $Want) {
            $aStr = if ($null -eq $Actual) { "<absent>" } else { ("0x{0:X8}" -f $Actual) }
            $wStr = if ($null -eq $Want)   { "<absent>" } else { ("0x{0:X8}" -f $Want) }
            $script:errors += "${Label}: got $aStr, expected $wStr"
        }
    }
    $script:errors = @()

    $wantArm     = if ($Expected -eq "Unarmed") { $null } else { $AGXW_UNIFIED_ARM }
    $wantDcpArm  = if ($Expected -eq "Unarmed") { $null } else { $DCP_SESSION_ARM_GATE8 }
    $wantPersist = if ($Expected -eq "Persistent") { [uint32]1 } else { $null }
    $wantLift    = if ($Expected -in @("GpuOneBoot", "Persistent")) { $AGXW_FIRST_DRAW_LIFT } else { $null }
    $want120Val  = if ($Want120) { [uint32]1 } else { $null }
    $wantHdrVal  = if ($WantHdr) { [uint32]1 } else { $null }

    Check-Val "AgxwStartMode"                (Get-DwordOrNull $driverKey "AgxwStartMode")       ([uint32]2)
    Check-Val "AgxwUnifiedArm"               (Get-DwordOrNull $driverKey "AgxwUnifiedArm")      $wantArm
    Check-Val "AgxwUnifiedPersist"           (Get-DwordOrNull $driverKey "AgxwUnifiedPersist")  $wantPersist
    Check-Val "Parameters\DcpSessionArm"     (Get-DwordOrNull $paramsKey "DcpSessionArm")       $wantDcpArm
    Check-Val "Parameters\DcpSessionPersist" (Get-DwordOrNull $paramsKey "DcpSessionPersist")   $wantPersist
    Check-Val "AgxwFirstDrawLift"            (Get-DwordOrNull $driverKey "AgxwFirstDrawLift")   $wantLift
    Check-Val "AgxwFirstDrawUmd"             (Get-DwordOrNull $driverKey "AgxwFirstDrawUmd")    $wantLift
    Check-Val "AgxwFirstDrawAll"             (Get-DwordOrNull $driverKey "AgxwFirstDrawAll")    $wantLift
    Check-Val "AgxwFirstDrawPresent"         (Get-DwordOrNull $driverKey "AgxwFirstDrawPresent") $wantLift
    Check-Val "J316cEnable120Hz"             (Get-DwordOrNull $driverKey "J316cEnable120Hz")    $want120Val
    Check-Val "J316cEnableHdr"               (Get-DwordOrNull $driverKey "J316cEnableHdr")      $wantHdrVal

    if ($script:errors.Count -gt 0) {
        Show-State
        throw ("Verification FAILED for ExpectMode=$Expected (120Hz=$Want120, Hdr=$WantHdr):`n  " + ($script:errors -join "`n  "))
    }
}

if ($Mode -eq "VerifyOnly") {
    if (-not $ExpectMode) {
        throw "VerifyOnly requires -ExpectMode (Unarmed | DisplayOnly | GpuOneBoot | Persistent)."
    }
    Assert-ExpectedState $ExpectMode ([bool]$Enable120Hz) ([bool]$EnableHdr)
    Write-Host "VerifyOnly PASS (ExpectMode=$ExpectMode, 120Hz=$([bool]$Enable120Hz), Hdr=$([bool]$EnableHdr)):"
    Show-State
    exit 0
}

if ($Mode -eq "Disarm") {
    foreach ($name in @(
        "AgxwUnifiedArm", "AgxwUnifiedPersist",
        "AgxwFirstDrawLift", "AgxwFirstDrawUmd", "AgxwFirstDrawAll", "AgxwFirstDrawPresent",
        "J316cEnable120Hz", "J316cEnableHdr"
    )) {
        Remove-ItemProperty -LiteralPath $driverKey -Name $name -ErrorAction SilentlyContinue
    }
    if (Test-Path -LiteralPath $paramsKey) {
        Remove-ItemProperty -LiteralPath $paramsKey -Name "DcpSessionArm"     -ErrorAction SilentlyContinue
        Remove-ItemProperty -LiteralPath $paramsKey -Name "DcpSessionPersist" -ErrorAction SilentlyContinue
    }
    Assert-ExpectedState "Unarmed" $false $false
    Write-Host "Disarmed successfully (all arms, persist, first-draw, 120Hz, and HDR values removed):"
    Show-State
    exit 0
}

if (-not (Test-Path -LiteralPath $paramsKey)) {
    New-Item -Path $paramsKey -Force | Out-Null
}

# Always write the two unified start arms
New-ItemProperty -LiteralPath $driverKey -Name "AgxwUnifiedArm" -PropertyType DWord -Value $AGXW_UNIFIED_ARM -Force | Out-Null
New-ItemProperty -LiteralPath $paramsKey -Name "DcpSessionArm"  -PropertyType DWord -Value $DCP_SESSION_ARM_GATE8 -Force | Out-Null

# Clear 120Hz / HDR by default so an old value cannot survive into a 60 Hz SDR boot (J2)
Remove-ItemProperty -LiteralPath $driverKey -Name "J316cEnable120Hz" -ErrorAction SilentlyContinue
Remove-ItemProperty -LiteralPath $driverKey -Name "J316cEnableHdr"   -ErrorAction SilentlyContinue

if ($Mode -eq "DisplayOnly") {
    foreach ($name in @("AgxwUnifiedPersist","AgxwFirstDrawLift","AgxwFirstDrawUmd","AgxwFirstDrawAll","AgxwFirstDrawPresent")) {
        Remove-ItemProperty -LiteralPath $driverKey -Name $name -ErrorAction SilentlyContinue
    }
    Remove-ItemProperty -LiteralPath $paramsKey -Name "DcpSessionPersist" -ErrorAction SilentlyContinue
}
elseif ($Mode -eq "GpuOneBoot") {
    Remove-ItemProperty -LiteralPath $driverKey -Name "AgxwUnifiedPersist" -ErrorAction SilentlyContinue
    Remove-ItemProperty -LiteralPath $paramsKey -Name "DcpSessionPersist"  -ErrorAction SilentlyContinue
    foreach ($name in @("AgxwFirstDrawLift","AgxwFirstDrawUmd","AgxwFirstDrawAll","AgxwFirstDrawPresent")) {
        New-ItemProperty -LiteralPath $driverKey -Name $name -PropertyType DWord -Value $AGXW_FIRST_DRAW_LIFT -Force | Out-Null
    }
}
elseif ($Mode -eq "Persistent") {
    New-ItemProperty -LiteralPath $driverKey -Name "AgxwUnifiedPersist" -PropertyType DWord -Value 1 -Force | Out-Null
    New-ItemProperty -LiteralPath $paramsKey -Name "DcpSessionPersist"  -PropertyType DWord -Value 1 -Force | Out-Null
    foreach ($name in @("AgxwFirstDrawLift","AgxwFirstDrawUmd","AgxwFirstDrawAll","AgxwFirstDrawPresent")) {
        New-ItemProperty -LiteralPath $driverKey -Name $name -PropertyType DWord -Value $AGXW_FIRST_DRAW_LIFT -Force | Out-Null
    }
}

if ($Enable120Hz -and $Mode -ne "DisplayOnly") {
    New-ItemProperty -LiteralPath $driverKey -Name "J316cEnable120Hz" -PropertyType DWord -Value 1 -Force | Out-Null
}
if ($EnableHdr -and $Mode -ne "DisplayOnly") {
    New-ItemProperty -LiteralPath $driverKey -Name "J316cEnableHdr" -PropertyType DWord -Value 1 -Force | Out-Null
}

$expect120 = [bool]($Enable120Hz -and $Mode -ne "DisplayOnly")
$expectHdr = [bool]($EnableHdr -and $Mode -ne "DisplayOnly")
Assert-ExpectedState $Mode $expect120 $expectHdr

Write-Host "Armed successfully (Mode=$Mode, 120Hz=$expect120, Hdr=$expectHdr). State verified:"
Show-State
