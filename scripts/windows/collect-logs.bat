@echo off
setlocal
cd /d "%~dp0"
title iwi2200 NDIS driver - collect logs
echo ============================================================
echo  iwi2200 NDIS 6.20 driver - log collector
echo ============================================================
echo.

net session >nul 2>&1
if errorlevel 1 (
  echo ERROR: this script must run as Administrator.
  pause
  exit /b 1
)

rem The package can live on a read-only USB stick. Pick a writable folder.
set "OUT="
call :mkfolder "%~dp0iwi2200-logs"
if not defined OUT call :mkfolder "%USERPROFILE%\Desktop\iwi2200-logs"
if not defined OUT call :mkfolder "%TEMP%\iwi2200-logs"
if not defined OUT goto no_folder
goto collected

:mkfolder
set "CAND=%~1"
set "IDX=1"
:mkloop
if not exist "%CAND%" goto mkcreate
set /a IDX+=1
if %IDX% GTR 50 exit /b 0
set "CAND=%~1-%IDX%"
goto mkloop
:mkcreate
mkdir "%CAND%" 2>nul
if not exist "%CAND%" exit /b 0
set "OUT=%CAND%"
exit /b 0

:no_folder
echo ERROR: no writable location for the logs.
echo        Copy the package to your user profile and run it again.
pause
exit /b 1

:collected
echo Collecting into:
echo   %OUT%
echo.

rem DebugView 4.81 works on Windows 7; the 5.x builds need Windows 8+
rem API-set DLLs and will not start. If a compatible dbgview.exe sits next
rem to this script, capture the kernel log. The registry marker below is
rem the primary proof that DriverEntry ran.
if exist dbgview.exe (
  echo   starting dbgview.exe in kernel capture mode ...
  start "" dbgview.exe /accepteula /k /l "%OUT%\dbgview.log"
  timeout /t 5 >nul
) else (
  echo   dbgview.exe not found: DbgPrint capture skipped.
)
echo.

ver > "%OUT%\ver.txt" 2>&1
systeminfo > "%OUT%\systeminfo.txt" 2>&1
bcdedit /enum {current} > "%OUT%\bcdedit.txt" 2>&1
wevtutil qe System /q:"*[System[(EventID=1001)]]" /f:text /c:10 /rd:true > "%OUT%\bugchecks.txt" 2>&1
wevtutil qe System /q:"*[System[(Level=1 or Level=2)]]" /f:text /c:30 /rd:true > "%OUT%\system-errors.txt" 2>&1
pnputil -e > "%OUT%\pnputil.txt" 2>&1
driverquery /v > "%OUT%\driverquery.txt" 2>&1
sc qc iwi2200 > "%OUT%\service.txt" 2>&1
reg query "HKLM\SYSTEM\CurrentControlSet\Services\iwi2200" /s >> "%OUT%\service.txt" 2>&1
sc start iwi2200 > "%OUT%\sc-start.txt" 2>&1
sc query iwi2200 >> "%OUT%\sc-start.txt" 2>&1
wmic path Win32_PnPEntity get DeviceID,Name,Status,ConfigManagerErrorCode /format:list > "%OUT%\pnp-devices.txt" 2>&1
copy /y "%SystemRoot%\INF\setupapi.dev.log" "%OUT%\setupapi.dev.log" >nul 2>&1
if exist "%OUT%\setupapi.dev.log" echo   setupapi.dev.log copied

if exist iwi2200-diag.exe goto have_diag
echo   iwi2200-diag.exe not found, skipping diag.txt
goto after_diag

:have_diag
iwi2200-diag.exe > "%OUT%\diag.txt" 2>&1
echo   diag.txt written

:after_diag
if exist dbgview.exe (
  timeout /t 5 >nul
  taskkill /im dbgview.exe /f >nul 2>&1
)
echo.
echo Done. Copy the whole folder back to the development machine:
echo   %OUT%
explorer "%OUT%"
pause
exit /b 0
