@echo off
setlocal EnableExtensions EnableDelayedExpansion
rem SPDX-License-Identifier: MIT
rem Windows 11 onto the internal SSD of a J316c, from WinPE. Read README.md first.
rem   install.cmd check     load the driver, find the partitions; formats and installs nothing
rem   install.cmd install   FORMATS the Windows partition named in layout.cmd, then installs
rem WinPE has find.exe but not findstr.exe. CRLF line ends are required.

set "HERE=%~dp0"
set "LOG=%HERE%install.log"
set "MODE=%~1"
if /i not "%MODE%"=="check" if /i not "%MODE%"=="install" (echo Usage: install.cmd check ^| install& exit /b 1)
>>"%LOG%" echo ==== %DATE% %TIME% %MODE% ====

call :say "[1] files"
for %%F in (layout.cmd settings.cmd unattend.xml bcd-work\bcd drivers\AppleNvme\AppleNvme.inf drivers\AppleNvme\BUILD-MODE.txt drivers\AicHal\HalExtAppleInterruptController.inf drivers\AicHal\HalExtAppleInterruptController.dll) do if not exist "%HERE%%%F" (call :say "STOP: %%F missing" & exit /b 1)
for %%V in (BOOT_OFFSET WIN_OFFSET WIN_LABEL FENCE_FIRST FENCE_COUNT IMAGE INDEX IMAGE_NAME) do set "%%V="
call "%HERE%layout.cmd"
call "%HERE%settings.cmd"
for %%V in (BOOT_OFFSET WIN_OFFSET WIN_LABEL FENCE_FIRST FENCE_COUNT IMAGE INDEX IMAGE_NAME) do if not defined %%V (call :say "STOP: %%V not set in layout.cmd or settings.cmd" & exit /b 1)
set "IMG=%~d0\%IMAGE%"
if not exist "%IMG%" (call :say "STOP: image not found" & exit /b 1)
set "NVME=%HERE%drivers\AppleNvme"
if /i "%MODE%"=="install" (
    for %%S in ("internal_boot=1" "require_read_only=0" "write_window_first_lba=%FENCE_FIRST%" "write_window_block_count=%FENCE_COUNT%") do (
        call :line "%NVME%\BUILD-MODE.txt" "%%~S"
        if errorlevel 1 (call :say "STOP: AppleNvme was not built for this layout" & exit /b 1)
    )
)

call :say "[2] image and boot store copy"
dism /Get-ImageInfo /ImageFile:"%IMG%" /Index:%INDEX% >"%TEMP%\img.txt" 2>&1
type "%TEMP%\img.txt" >>"%LOG%"
call :line "%TEMP%\img.txt" "Name : %IMAGE_NAME%"
if errorlevel 1 (call :say "STOP: image index does not have the name in settings.cmd" & exit /b 1)
rem bcdedit rewrites a store it reads, so look at a temporary copy.
copy /y "%HERE%bcd-work\bcd" "%TEMP%\bcdcheck" >nul || (call :say "STOP: cannot copy the boot store" & exit /b 1)
bcdedit /store "%TEMP%\bcdcheck" /enum osloader >"%TEMP%\bcd0.txt" 2>&1
type "%TEMP%\bcd0.txt" >>"%LOG%"
call :cnt "%TEMP%\bcd0.txt" "identifier" N
if not "!N!"=="1" (call :say "STOP: the boot store copy must hold exactly one loader entry, WinPE" & exit /b 1)
call :cnt "%TEMP%\bcd0.txt" "winpe                   Yes" N
if not "!N!"=="1" (call :say "STOP: the entry in the boot store copy is not WinPE" & exit /b 1)

call :say "[3] SSD driver"
call :run mountvol /n
if not "!RC!"=="0" (call :say "STOP: cannot turn off automatic mounting" & exit /b 1)
call :run drvload "%NVME%\AppleNvme.inf"
if not "!RC!"=="0" (call :say "STOP: driver did not load. Power off before another try" & exit /b 1)
ping -n 6 127.0.0.1 >nul

call :say "[4] partitions, by position and type"
set "HITS=0"
for /l %%D in (0,1,7) do (
    >"%TEMP%\d.txt" echo select disk %%D
    diskpart /s "%TEMP%\d.txt" >nul 2>&1
    if not errorlevel 1 call :scan %%D
)
if not "!HITS!"=="1" (call :say "STOP: found !HITS! disks with both partitions, want 1" & exit /b 1)
call :say "    disk !DISK!, Windows partition !PART!"
if /i "%MODE%"=="check" (call :say "CHECK OK. Nothing was formatted or installed" & exit /b 0)

call :say "[5] confirm"
if exist W:\ (call :say "STOP: letter W: is in use" & exit /b 1)
(echo select disk !DISK!& echo select partition !PART!& echo assign letter=W)>"%TEMP%\d.txt"
call :run diskpart /s "%TEMP%\d.txt"
if not "!RC!"=="0" (call :say "STOP: cannot assign W:" & exit /b 1)
set "LAB="
for /f "tokens=1,2,3,4,5,*" %%A in ('vol W: 2^>nul') do if /i "%%A %%B %%C %%D %%E"=="Volume in drive W is" set "LAB=%%F"
if not "!LAB!"=="%WIN_LABEL%" (call :say "STOP: W: does not have the label in layout.cmd" & exit /b 1)
if exist W:\Windows (call :say "STOP: W: already holds a Windows folder. Erase it from macOS if you mean it" & exit /b 1)
(echo select disk !DISK!& echo detail disk& echo select partition !PART!& echo detail partition)>"%TEMP%\d.txt"
diskpart /s "%TEMP%\d.txt"
echo.
echo Everything on the partition above, label %WIN_LABEL%, will be ERASED.
set "ANS="
set /p "ANS=Type ERASE %WIN_LABEL% to continue: "
if not "!ANS!"=="ERASE %WIN_LABEL%" (call :say "Cancelled. Nothing was formatted" & exit /b 1)

call :say "[6] format and apply the image, 5 to 60 minutes"
(echo select disk !DISK!& echo select partition !PART!& echo format fs=ntfs label=%WIN_LABEL% quick)>"%TEMP%\d.txt"
call :run diskpart /s "%TEMP%\d.txt"
if not "!RC!"=="0" (call :say "STOP: format failed" & exit /b 1)
set "SWM="
if /i "%IMG:~-4%"==".swm" set SWM=/SWMFile:"%IMG:~0,-4%*.swm"
call :run dism /Apply-Image /ImageFile:"%IMG%" !SWM! /Index:%INDEX% /ApplyDir:W:\
if not "!RC!"=="0" (call :say "STOP: image not applied" & exit /b 1)
if not exist W:\Windows\System32\ntoskrnl.exe (call :say "STOP: no Windows after apply" & exit /b 1)

call :say "[7] drivers"
copy /y "%HERE%drivers\AicHal\HalExtAppleInterruptController.dll" W:\Windows\System32\ >>"%LOG%" 2>&1 || (call :say "STOP: HAL extension not copied" & exit /b 1)
for %%I in (AicHal\HalExtAppleInterruptController.inf AppleNvme\AppleNvme.inf) do (
    call :run dism /Image:W:\ /Add-Driver /Driver:"%HERE%drivers\%%I" /ForceUnsigned
    if not "!RC!"=="0" (call :say "STOP: driver not added: %%I" & exit /b 1)
)
for %%P in (AppleSpi3Diag AppleDart AppleKbdBacklight) do if exist "%HERE%drivers\%%P\%%P.inf" (
    call :run dism /Image:W:\ /Add-Driver /Driver:"%HERE%drivers\%%P\%%P.inf" /ForceUnsigned
    if not "!RC!"=="0" call :say "    WARNING: %%P not added"
)

call :say "[8] offline registry"
call :run reg load HKLM\AUR_SYS W:\Windows\System32\config\SYSTEM
if not "!RC!"=="0" (call :say "STOP: SYSTEM not loaded" & exit /b 1)
set "OK=1"
call :run reg add "HKLM\AUR_SYS\ControlSet001\Control\OSExtensionDatabase\VEN_APPL&DEV_0008" /v HALExtension /t REG_SZ /d HalExtAppleInterruptController.dll /f
if not "!RC!"=="0" set "OK=0"
call :run reg add "HKLM\AUR_SYS\ControlSet001\Control\Power" /v HibernateEnabled /t REG_DWORD /d 0 /f
rem Boot start and the boot-time device database: without either, stop code 0x7B.
reg query "HKLM\AUR_SYS\ControlSet001\Services\AppleNvmeSart3" /v Start >"%TEMP%\q.txt" 2>&1
type "%TEMP%\q.txt" >>"%LOG%"
call :cnt "%TEMP%\q.txt" "0x0" N
if not "!N!"=="1" set "OK=0"
reg query "HKLM\AUR_SYS\DriverDatabase\DeviceIds\ACPI\NTAS2003" >"%TEMP%\q.txt" 2>&1
type "%TEMP%\q.txt" >>"%LOG%"
call :cnt "%TEMP%\q.txt" ".inf" N
if "!N!"=="0" set "OK=0"
call :run reg unload HKLM\AUR_SYS
if not "!RC!"=="0" set "OK=0"
if not "!OK!"=="1" (call :say "STOP: SSD driver or HAL extension not set for boot" & exit /b 1)
call :run reg load HKLM\AUR_SW W:\Windows\System32\config\SOFTWARE
if not "!RC!"=="0" (call :say "STOP: SOFTWARE not loaded" & exit /b 1)
call :run reg add "HKLM\AUR_SW\Microsoft\Windows\CurrentVersion\OOBE" /v BypassNRO /t REG_DWORD /d 1 /f
call :run reg add "HKLM\AUR_SW\Policies\Microsoft\Windows\WindowsUpdate\AU" /v NoAutoUpdate /t REG_DWORD /d 1 /f
call :run reg add "HKLM\AUR_SW\Policies\Microsoft\Windows\WindowsUpdate" /v ExcludeWUDriversInQualityUpdate /t REG_DWORD /d 1 /f
call :run reg unload HKLM\AUR_SW
if not "!RC!"=="0" (call :say "STOP: SOFTWARE not unloaded" & exit /b 1)
if not exist W:\Windows\Panther mkdir W:\Windows\Panther
copy /y "%HERE%unattend.xml" W:\Windows\Panther\unattend.xml >>"%LOG%" 2>&1 || (call :say "STOP: unattend.xml not copied" & exit /b 1)

call :say "[9] Specialize.xml: remove the two online SpBcd lines"
set "SPD=W:\Windows\System32\Sysprep\ActionFiles"
set "SPX=%SPD%\Specialize.xml"
call :cnt "%SPX%" "Sysprep_Online_Specialize_Bcd" N1
call :cnt "%SPX%" "Sysprep_Offline_Specialize_Bcd" F1
if not "!N1!/!F1!"=="2/2" (call :say "STOP: Specialize.xml is not as expected" & exit /b 1)
type "%SPX%" | find /v "Sysprep_Online_Specialize_Bcd" >"%TEMP%\spx.xml"
call :run icacls "%SPX%" /save "%TEMP%\spx.acl"
call :run takeown /f "%SPX%"
call :run icacls "%SPX%" /grant *S-1-5-18:F *S-1-5-32-544:F
copy /y "%TEMP%\spx.xml" "%SPX%" >>"%LOG%" 2>&1 || (call :say "STOP: Specialize.xml not written" & exit /b 1)
call :run icacls "%SPD%" /restore "%TEMP%\spx.acl"
rem Owner back to TrustedInstaller.
call :run icacls "%SPX%" /setowner *S-1-5-80-956008885-3418522649-1831038044-1853292631-2271478464
call :cnt "%SPX%" "Sysprep_Online_Specialize_Bcd" N2
call :cnt "%SPX%" "Sysprep_Offline_Specialize_Bcd" F2
if not "!N2!/!F2!"=="0/2" (call :say "STOP: Specialize.xml wrong after the edit" & exit /b 1)

call :say "[10] boot entry, in a copy only"
set "BCD=%TEMP%\bcdnew"
set "NEW=%HERE%bcd-work\bcd.new"
if exist "%NEW%" del "%NEW%"
if exist "%NEW%" (call :say "STOP: cannot remove an old bcd.new" & exit /b 1)
copy /y "%HERE%bcd-work\bcd" "%BCD%" >nul || (call :say "STOP: cannot copy the boot store" & exit /b 1)
set "ID="
for /f "tokens=2 delims={}" %%G in ('bcdedit /store "%BCD%" /copy {default} /d "Windows 11"') do set "ID={%%G}"
if not defined ID (call :say "STOP: no new boot entry" & exit /b 1)
set "OK=1"
call :bcd /set !ID! device partition=W:
call :bcd /set !ID! osdevice partition=W:
call :bcd /set !ID! path \Windows\system32\winload.efi
call :bcd /set !ID! systemroot \Windows
call :bcd /deletevalue !ID! winpe
call :bcd /set !ID! testsigning on
call :bcd /set !ID! nointegritychecks on
call :bcd /set !ID! recoveryenabled No
call :bcd /set !ID! bootstatuspolicy IgnoreAllFailures
call :bcd /displayorder !ID! /addfirst
call :bcd /default !ID!
call :bcd /timeout 5
if not "!OK!"=="1" (call :say "STOP: boot entry incomplete" & exit /b 1)
rem Mark as system store, then save the whole store to a new file. Checking with
rem reg query on the loaded store is not enough: the value can sit in the log only.
call :run reg load HKLM\AUR_BCD "%BCD%"
if not "!RC!"=="0" (call :say "STOP: boot store not loaded" & exit /b 1)
call :run reg add HKLM\AUR_BCD\Description /v System /t REG_DWORD /d 1 /f
call :run reg add HKLM\AUR_BCD\Description /v TreatAsSystem /t REG_DWORD /d 1 /f
call :run reg save HKLM\AUR_BCD "%NEW%" /y
set "SAVED=!RC!"
call :run reg unload HKLM\AUR_BCD
if not "!SAVED!"=="0" (call :say "STOP: boot store not saved" & exit /b 1)
copy /y "%NEW%" "%TEMP%\bcdproof" >nul
call :run reg load HKLM\AUR_BCD "%TEMP%\bcdproof"
reg query HKLM\AUR_BCD\Description >"%TEMP%\q.txt" 2>&1
type "%TEMP%\q.txt" >>"%LOG%"
call :run reg unload HKLM\AUR_BCD
call :cnt "%TEMP%\q.txt" "0x1" N
if not "!N!"=="2" (del "%NEW%" & call :say "STOP: marks missing in the saved boot store" & exit /b 1)
call :say "DONE. Shut down with: wpeutil shutdown"
call :say "Then in macOS: check the partition table and copy bcd-work\bcd.new over the BCD on the FAT32 partition"
exit /b 0

:scan
rem A disk counts only if it holds BOTH partitions at the exact positions, both Basic Data.
set "B=" & set "P="
for /l %%K in (1,1,24) do (
    (echo select disk %1& echo select partition %%K& echo detail partition)>"%TEMP%\p.txt"
    diskpart /s "%TEMP%\p.txt" >"%TEMP%\p.out" 2>&1
    if not errorlevel 1 (
        set "OFF="
        for /f "tokens=4" %%O in ('type "%TEMP%\p.out" ^| find "Offset in Bytes:"') do set "OFF=%%O"
        find /i "ebd0a0a2-b9e5-4433-87c0-68b6b72699c7" "%TEMP%\p.out" >nul
        if not errorlevel 1 (
            if "!OFF!"=="%BOOT_OFFSET%" set "B=%%K"
            if "!OFF!"=="%WIN_OFFSET%" set "P=%%K"
        )
    )
)
if defined B if defined P (set /a HITS+=1 & set "DISK=%1" & set "PART=!P!")
exit /b 0

:line
rem Is there a line equal to the second argument? 0 yes, 1 no
for /f "usebackq delims=" %%L in ("%~1") do if "%%L"=="%~2" exit /b 0
exit /b 1

:cnt
rem Number of lines in %1 that contain %2, into %3
set "%~3="
for /f %%N in ('type "%~1" ^| find /c "%~2"') do set "%~3=%%N"
exit /b 0

:bcd
call :run bcdedit /store "%BCD%" %*
if not "!RC!"=="0" set "OK=0"
exit /b 0

:say
echo %~1
>>"%LOG%" echo %~1
exit /b 0

:run
>>"%LOG%" echo [run] %*
%* >>"%LOG%" 2>&1
set "RC=%errorlevel%"
>>"%LOG%" echo [exit %RC%]
exit /b 0
