@echo off
setlocal
cd /d "%~dp0"
title iwi2200 NDIS driver - install
echo ============================================================
echo  iwi2200 NDIS 6.20 driver installer - Windows 7 x86
echo ============================================================
echo.

net session >nul 2>&1
if errorlevel 1 (
  echo ERROR: this script must run as Administrator.
  echo        Close it, right click - "Run as administrator".
  pause
  exit /b 1
)

if not exist iwi2200.inf (
  echo ERROR: iwi2200.inf not found next to this script.
  pause
  exit /b 1
)

echo This Stage 1 package is UNSIGNED and does NOT bring Wi-Fi up yet.
echo It only proves that the driver loads and writes its debug marker.
echo If you want working Wi-Fi now, use the Microsoft/Intel NETw2v32
echo driver from the Microsoft Update Catalog instead.
echo.
echo Installing this package force-replaces any driver currently bound
echo to the 2200BG adapter, including a working Intel driver.
echo.

echo [1/5] enabling test signing ...
bcdedit /set testsigning on >nul
if errorlevel 1 echo   WARNING: bcdedit failed, enable TESTSIGNING manually.

echo [2/5] trusting the test certificate, if shipped ...
if exist iwi2200-test.crt goto trust_cert
echo   no iwi2200-test.crt here - skipping.
echo   An unsigned x86 build normally still loads with TESTSIGNING on.
goto stage_package

:trust_cert
certutil -addstore Root iwi2200-test.crt >nul
certutil -addstore TrustedPublisher iwi2200-test.crt >nul
echo   certificate added to Root and TrustedPublisher.

:stage_package
echo [3/5] staging the driver package ...
pnputil -a iwi2200.inf
if errorlevel 1 goto stage_failed
goto bind_package

:stage_failed
echo   WARNING: pnputil -a failed. Check setupapi.dev.log and collect-logs.bat.

:bind_package
echo [4/5] binding the driver to PCI\VEN_8086&DEV_4220 ...
if exist iwi2200-bind.exe goto have_bind_tool
echo   iwi2200-bind.exe not found, falling back to pnputil -i -a.
pnputil -i -a iwi2200.inf
goto packages

:have_bind_tool
iwi2200-bind.exe
if errorlevel 1 goto bind_failed
goto packages

:bind_failed
echo   Binding failed - use the manual Device Manager steps below.

:packages
echo [5/5] driver packages mentioning iwi2200:
pnputil -e | findstr /i "iwi2200"

echo.
echo NEXT STEPS
echo   1. Reboot. TESTSIGNING only takes effect after a reboot.
echo   2. If binding failed, update the adapter manually:
echo      Device Manager - Network adapters - Intel PRO/Wireless 2200BG -
echo      Update driver - Browse my computer - Let me pick -
echo      Have Disk - iwi2200.inf - Intel PRO/Wireless 2200BG -
echo      confirm "Install this driver software anyway".
echo   3. Run iwi2200-diag.exe and collect-logs.bat.
echo.
echo Stage 1 deliberately leaves the adapter down: code 10 is expected.
echo To return to working Wi-Fi later, reinstall the official Intel driver.
echo.
pause
exit /b 0
