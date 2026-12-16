@echo off
setlocal enabledelayedexpansion
cd /d "%~dp0"
title iwi2200 NDIS driver - uninstall
echo Removing the iwi2200 driver package ...
echo.

net session >nul 2>&1
if errorlevel 1 (
  echo ERROR: run this script as Administrator.
  pause
  exit /b 1
)

set FOUND=0
for %%F in ("%SystemRoot%\inf\oem*.inf") do (
  findstr /i /c:"iwi2200.sys" "%%~fF" >nul 2>&1
  if not errorlevel 1 (
    echo deleting package %%~nxF
    rem Windows 7 pnputil requires -f BEFORE the action.
    pnputil -f -d "%%~nxF"
    set FOUND=1
  )
)

if "%FOUND%"=="0" echo   no oem*.inf package mentioning iwi2200.sys found.

sc query iwi2200 >nul 2>&1
if not errorlevel 1 (
  echo deleting service iwi2200
  sc stop iwi2200 >nul 2>&1
  sc delete iwi2200
)

echo.
echo Done. Reboot, then install the official Intel driver if you need Wi-Fi.
echo To turn test signing off again:  bcdedit /set testsigning off
echo.
echo This script does NOT remove the official NETw2v32 Intel driver.
pause
exit /b 0
