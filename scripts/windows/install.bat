@echo off
setlocal
cd /d "%~dp0"
title iwi2200 NDIS driver - install
echo ============================================================
echo  iwi2200 NDIS 6.20 driver installer (Acer Aspire 1640, Win7 x86)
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

echo [1/4] enabling test signing ...
bcdedit /set testsigning on >nul
if errorlevel 1 echo   WARNING: bcdedit failed, enable TESTSIGNING manually.

echo [2/4] trusting the test certificate ...
if exist iwi2200-test.crt (
  certutil -addstore Root iwi2200-test.crt >nul
  certutil -addstore TrustedPublisher iwi2200-test.crt >nul
  echo   certificate added to Root and TrustedPublisher.
) else (
  echo   no iwi2200-test.crt here - skipping.
  echo   An unsigned build needs "Disable Driver Signature Enforcement"
  echo   in the F8 boot menu.
)

echo [3/4] installing the driver package ...
pnputil -i -a iwi2200.inf
if errorlevel 1 (
  echo   pnputil -i -a failed, trying pnputil -a ...
  pnputil -a iwi2200.inf
)

echo [4/4] driver packages mentioning iwi2200:
pnputil -e | findstr /i "iwi2200"

echo.
echo If the device is still bound to another driver:
echo   Device Manager - Network adapters - Intel PRO/Wireless 2200BG -
echo   Update driver - Browse my computer - Let me pick -
echo   Intel PRO/Wireless 2200BG (NDIS 6.20).
echo.
echo Reboot, then run collect-logs.bat.
pause
exit /b 0
