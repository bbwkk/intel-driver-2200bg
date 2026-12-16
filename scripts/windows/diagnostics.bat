@echo off
setlocal
cd /d "%~dp0"
title iwi2200 diagnostics
iwi2200-diag.exe
echo.
pause
exit /b 0
