; iwi2200 NDIS 6.20 driver installer (NSIS 3, Unicode).
;
; Build (Linux, cross compiled):
;   makensis -INPUTCHARSET UTF8 -DDIST=/abs/dist -DPRODUCT_VERSION=0.2.0 \
;            -DDRIVER_VERSION=0.2.0.0 -DOUTFILE=dist/iwi2200-setup-0.2.0.exe \
;            installer/iwi2200.nsi
;
; The installer mirrors the gma900 graphical installer:
;   * enables test signing (bcdedit testsigning on), trusts iwi2200-test.crt
;     when shipped, stages the INF (pnputil -a) and force-binds the package to
;     the 2200BG adapter (iwi2200-bind.exe, newdev API);
;   * registers an uninstall entry, Start Menu shortcuts and a native
;     uninstaller (iwi2200-uninstall.exe + NSIS uninstall.exe);
;   * supports /S (silent install) and uninstall.exe /S.
;
; Stage 1 warning: this package reads the EEPROM MAC, still does NOT bring
; Wi-Fi up, and replaces whatever driver is currently bound to
; PCI\VEN_8086&DEV_4220, including the working official Intel 9.1.2.10
; NETw2v32 driver.

Unicode true
SetCompressor /SOLID lzma

!include "MUI2.nsh"
!include "nsDialogs.nsh"
!include "LogicLib.nsh"
!include "WinVer.nsh"
!include "x64.nsh"

!ifndef PRODUCT_VERSION
  !define PRODUCT_VERSION "0.0.0"
!endif
!ifndef DRIVER_VERSION
  !define DRIVER_VERSION "0.0.0.0"
!endif
!ifndef DIST
  !error "DIST must be defined (the dist/ directory)"
!endif
!ifndef OUTFILE
  !define OUTFILE "iwi2200-setup.exe"
!endif

Name "iwi2200 NDIS 6.20 driver"
OutFile "${OUTFILE}"
InstallDir "$PROGRAMFILES32\iwi2200"
InstallDirRegKey HKLM "Software\iwi2200" "InstallDir"
RequestExecutionLevel admin

VIProductVersion "${DRIVER_VERSION}"
VIAddVersionKey "ProductName" "Intel PRO/Wireless 2200BG NDIS 6.20 driver"
VIAddVersionKey "CompanyName" "bbwk"
VIAddVersionKey "FileDescription" "iwi2200 driver installer"
VIAddVersionKey "FileVersion" "${PRODUCT_VERSION}"
VIAddVersionKey "ProductVersion" "${PRODUCT_VERSION}"
VIAddVersionKey "LegalCopyright" "MIT"

; ---------------------------------------------------------------- strings --
LangString INSTALLER_TITLE   1033 "iwi2200 NDIS 6.20 driver for Intel PRO/Wireless 2200BG"
LangString INSTALLER_TITLE   1049 "Драйвер iwi2200 NDIS 6.20 для Intel PRO/Wireless 2200BG"

LangString OPTIONS_TITLE     1033 "Install options"
LangString OPTIONS_TITLE     1049 "Параметры установки"
LangString OPTIONS_SUBTITLE  1033 "Choose what to do before the driver is bound to the adapter"
LangString OPTIONS_SUBTITLE  1049 "Что сделать перед привязкой драйвера к адаптеру"
LangString OPTIONS_TEXT      1033 "Stage 1 is an unsigned experimental build. It resets the 2200BG and reads the MAC from EEPROM, but it still does NOT bring Wi-Fi up. Installing it force-replaces any driver bound to the 2200BG adapter, including the working official Intel 9.1.2.10 (NETw2v32) driver. Use it only for Stage 1 testing and keep the official package available to restore Wi-Fi. Test signing can be enabled here (a reboot is needed)."
LangString OPTIONS_TEXT      1049 "Это неподписанная экспериментальная сборка этапа 1. Она сбрасывает 2200BG и читает MAC из EEPROM, но всё ещё НЕ поднимает Wi-Fi. Установка принудительно заменит драйвер адаптера 2200BG, включая рабочий официальный Intel 9.1.2.10 (NETw2v32). Используйте её только для проверки этапа 1 и сохраните официальный пакет, чтобы вернуть Wi-Fi. Здесь можно включить тестовую подпись (понадобится перезагрузка)."
LangString OPTIONS_TESTSIGN  1033 "Enable test signing (bcdedit /set testsigning on)"
LangString OPTIONS_TESTSIGN  1049 "Включить тестовую подпись (bcdedit /set testsigning on)"
LangString OPTIONS_DIAG      1033 "Run the diagnostic tool after installation"
LangString OPTIONS_DIAG      1049 "Запустить диагностику после установки"

LangString MSG_X64           1033 "This driver is built for 32-bit Windows 7. 64-bit Windows cannot load an x86 kernel driver."
LangString MSG_X64           1049 "Драйвер собран для 32-битной Windows 7. 64-битная Windows не может загрузить x86-драйвер ядра."
LangString MSG_OLDOS         1033 "This driver requires Windows 7 or newer."
LangString MSG_OLDOS         1049 "Для этого драйвера нужна Windows 7 или новее."
LangString MSG_PNP_FAILED    1033 "The driver package could not be staged (pnputil -a). The installer will continue with the binding, but it will likely fail. Run the log collector and check setupapi.dev.log."
LangString MSG_PNP_FAILED    1049 "Не удалось добавить пакет драйвера (pnputil -a). Установщик всё равно попробует привязать драйвер, но шансов мало. Запустите сбор логов и проверьте setupapi.dev.log."
LangString MSG_BIND_FAILED   1033 "The files were copied, but no 2200BG adapter could be bound. Check Device Manager and run the log collector. If Wi-Fi worked before, install the official Intel 9.1.2.10 driver again."
LangString MSG_BIND_FAILED   1049 "Файлы скопированы, но привязать пакет к адаптеру 2200BG не удалось. Проверьте Диспетчер устройств и соберите логи. Если Wi-Fi работал раньше, снова установите официальный драйвер Intel 9.1.2.10."
LangString MSG_BIND_REBOOT   1033 "The previous iwi2200 service is still loaded by Windows and is marked for deletion, so the new package cannot be bound in this session. Reboot the computer, then run the installer again."
LangString MSG_BIND_REBOOT   1049 "Предыдущая служба iwi2200 ещё загружена Windows и помечена на удаление — привязать новый пакет в этой сессии нельзя. Перезагрузите компьютер и снова запустите установщик."
LangString MSG_DONE          1033 "Installation finished. Reboot to apply test signing. Stage 1 reads the EEPROM MAC but deliberately leaves the adapter down: Device Manager is expected to show code 10. Wi-Fi still does not work; install the official Intel driver when you need it."
LangString MSG_DONE          1049 "Установка завершена. Перезагрузите компьютер, чтобы применилась тестовая подпись. Этап 1 читает MAC из EEPROM, но намеренно оставляет адаптер выключенным: ожидается код 10 в Диспетчере устройств. Wi-Fi всё ещё не работает; установите официальный драйвер Intel, когда он понадобится."
LangString MSG_UNINSTALL     1033 "Remove the iwi2200 driver and its service?"
LangString MSG_UNINSTALL     1049 "Удалить драйвер iwi2200 и его службу?"
LangString MSG_UNINSTALL_OK  1033 "The iwi2200 driver was removed. Reboot, then install the official Intel driver if you need Wi-Fi."
LangString MSG_UNINSTALL_OK  1049 "Драйвер iwi2200 удалён. Перезагрузите компьютер, а затем установите официальный драйвер Intel, если нужен Wi-Fi."
LangString SHORTCUT_DIAG     1033 "Diagnostics (iwi2200-diag)"
LangString SHORTCUT_DIAG     1049 "Диагностика (iwi2200-diag)"
LangString SHORTCUT_LOGS     1033 "Collect logs"
LangString SHORTCUT_LOGS     1049 "Собрать логи"
LangString SHORTCUT_REPORT   1033 "Collect report (one zip)"
LangString SHORTCUT_REPORT   1049 "Собрать отчёт (один zip)"
LangString SHORTCUT_UNINST   1033 "Uninstall iwi2200 driver"
LangString SHORTCUT_UNINST   1049 "Удалить драйвер iwi2200"
LangString UNINSTALL_DISPLAY 1033 "Intel PRO/Wireless 2200BG driver (iwi2200) ${PRODUCT_VERSION}"
LangString UNINSTALL_DISPLAY 1049 "Драйвер Intel PRO/Wireless 2200BG (iwi2200) ${PRODUCT_VERSION}"

; ----------------------------------------------------------------- pages --
!define MUI_WELCOMEPAGE_TITLE "$(INSTALLER_TITLE)"
!define MUI_WELCOMEPAGE_TEXT "This wizard installs the EXPERIMENTAL iwi2200 NDIS 6.20 driver (${PRODUCT_VERSION}) for the Intel PRO/Wireless 2200BG on 32-bit Windows 7.$\r$\n$\r$\nStage 1 resets the 2200BG and reads the MAC address from the EEPROM, but it does NOT bring Wi-Fi up. It is an unsigned test build and installing it force-replaces any driver bound to the adapter, including the working official Intel 9.1.2.10 (NETw2v32) driver. Use it only for driver testing and keep the official package available to restore Wi-Fi.$\r$\n$\r$\nThe uninstaller removes the iwi2200 driver package, the service and the shortcuts. Reboot afterwards."

!insertmacro MUI_PAGE_WELCOME
Page custom OptionsPageCreate OptionsPageLeave
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Russian"

; ------------------------------------------------------------------ vars --
Var TestSigningCheckbox
Var RunDiagCheckbox
Var TestSigningFlag
Var RunDiagFlag
Var BindResult

Function .onInit
  ${IfNot} ${Silent}
    !insertmacro MUI_LANGDLL_DISPLAY
  ${EndIf}

  ${If} ${RunningX64}
    MessageBox MB_OK|MB_ICONSTOP "$(MSG_X64)"
    Abort
  ${EndIf}
  ${IfNot} ${AtLeastWin7}
    MessageBox MB_OK|MB_ICONSTOP "$(MSG_OLDOS)"
    Abort
  ${EndIf}

  ; defaults, also used by /S
  StrCpy $TestSigningFlag "1"
  StrCpy $RunDiagFlag "0"
FunctionEnd

Function OptionsPageCreate
  !insertmacro MUI_HEADER_TEXT "$(OPTIONS_TITLE)" "$(OPTIONS_SUBTITLE)"
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}

  ${NSD_CreateLabel} 0 0 100% 72u "$(OPTIONS_TEXT)"
  Pop $0
  ${NSD_CreateCheckbox} 0 80u 100% 12u "$(OPTIONS_TESTSIGN)"
  Pop $TestSigningCheckbox
  ${NSD_Check} $TestSigningCheckbox
  ${NSD_CreateCheckbox} 0 96u 100% 12u "$(OPTIONS_DIAG)"
  Pop $RunDiagCheckbox
  ${NSD_Check} $RunDiagCheckbox
  nsDialogs::Show
FunctionEnd

Function OptionsPageLeave
  ${NSD_GetState} $TestSigningCheckbox $0
  StrCpy $TestSigningFlag $0
  ${NSD_GetState} $RunDiagCheckbox $0
  StrCpy $RunDiagFlag $0
FunctionEnd

; --------------------------------------------------------------- install --
Section "Install"
  SetOutPath "$INSTDIR"
  File "${DIST}\iwi2200.sys"
  File "${DIST}\iwi2200.inf"
  File "${DIST}\iwi2200-diag.exe"
  File "${DIST}\iwi2200-bind.exe"
  File "${DIST}\iwi2200-uninstall.exe"
  File "${DIST}\iwi2200-report.exe"
  File "${DIST}\iwi2200-rootdev.exe"
  File "${DIST}\README-INSTALL.txt"
  File "${DIST}\collect-logs.bat"
  File "${DIST}\diagnostics.bat"
  File "${DIST}\uninstall.bat"
  !if /FileExists "${DIST}\iwi2200-test.crt"
    File "${DIST}\iwi2200-test.crt"
  !endif

  DetailPrint "Registering install information..."
  WriteRegStr HKLM "Software\iwi2200" "InstallDir" "$INSTDIR"
  WriteRegStr HKLM "Software\iwi2200" "Version" "${PRODUCT_VERSION}"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\iwi2200" "DisplayName" "$(UNINSTALL_DISPLAY)"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\iwi2200" "DisplayVersion" "${PRODUCT_VERSION}"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\iwi2200" "Publisher" "bbwk"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\iwi2200" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\iwi2200" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\iwi2200" "NoModify" 1
  WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\iwi2200" "NoRepair" 1
  WriteUninstaller "$INSTDIR\uninstall.exe"

  CreateDirectory "$SMPROGRAMS\iwi2200"
  CreateShortCut "$SMPROGRAMS\iwi2200\$(SHORTCUT_DIAG).lnk" "$INSTDIR\diagnostics.bat"
  CreateShortCut "$SMPROGRAMS\iwi2200\$(SHORTCUT_LOGS).lnk" "$INSTDIR\collect-logs.bat"
  CreateShortCut "$SMPROGRAMS\iwi2200\$(SHORTCUT_REPORT).lnk" "$INSTDIR\iwi2200-report.exe"
  CreateShortCut "$SMPROGRAMS\iwi2200\$(SHORTCUT_UNINST).lnk" "$INSTDIR\uninstall.exe"

  ${If} $TestSigningFlag == "1"
    DetailPrint "Enabling test signing..."
    nsExec::ExecToLog 'bcdedit.exe /set testsigning on'
    Pop $0
    WriteRegStr HKLM "Software\iwi2200" "TestsigningEnabled" "1"
  ${EndIf}

  ${If} ${FileExists} "$INSTDIR\iwi2200-test.crt"
    DetailPrint "Trusting the test certificate..."
    nsExec::ExecToLog 'certutil.exe -addstore Root "$INSTDIR\iwi2200-test.crt"'
    Pop $0
    nsExec::ExecToLog 'certutil.exe -addstore TrustedPublisher "$INSTDIR\iwi2200-test.crt"'
    Pop $0
  ${EndIf}

  ; Stop (do not delete) the service: NDIS may still hold it, and deleting it
  ; would leave it "marked for deletion" so the package could not bind until
  ; a reboot.  The INF adds to / updates the existing service instead.
  DetailPrint "Stopping a previously started iwi2200 service..."
  nsExec::ExecToLog 'sc.exe stop iwi2200'
  Pop $0

  DetailPrint "Staging the driver package (pnputil -a)..."
  nsExec::ExecToStack 'pnputil.exe -a "$INSTDIR\iwi2200.inf"'
  Pop $0
  Pop $1
  ${If} $0 != 0
    MessageBox MB_OK|MB_ICONEXCLAMATION "$(MSG_PNP_FAILED)"
  ${EndIf}

  DetailPrint "Binding the driver to the 2200BG adapter..."
  nsExec::ExecToStack '"$INSTDIR\iwi2200-bind.exe"'
  Pop $BindResult
  Pop $1
  ${If} $BindResult == "4"
    MessageBox MB_OK|MB_ICONEXCLAMATION "$(MSG_BIND_REBOOT)"
    SetRebootFlag true
  ${ElseIf} $BindResult != 0
    MessageBox MB_OK|MB_ICONEXCLAMATION "$(MSG_BIND_FAILED)"
  ${EndIf}

  ${If} $RunDiagFlag == "1"
    ${IfNot} ${Silent}
      nsExec::ExecToStack '"$INSTDIR\iwi2200-diag.exe"'
      Pop $0
      Pop $1
      FileOpen $2 "$INSTDIR\diag.txt" w
      FileWrite $2 $1
      FileClose $2
      ExecShell "open" "$INSTDIR\diag.txt"
    ${EndIf}
  ${EndIf}

  ${If} $TestSigningFlag == "1"
    SetRebootFlag true
  ${EndIf}
SectionEnd

; ------------------------------------------------------------- uninstall --
Section "Uninstall"
  DetailPrint "Removing the driver package and service..."
  ${If} ${FileExists} "$INSTDIR\iwi2200-uninstall.exe"
    nsExec::ExecToLog '"$INSTDIR\iwi2200-uninstall.exe"'
    Pop $0
  ${EndIf}

  ReadRegStr $0 HKLM "Software\iwi2200" "TestsigningEnabled"
  ${If} $0 == "1"
    DetailPrint "Turning test signing off..."
    nsExec::ExecToLog 'bcdedit.exe /set testsigning off'
    Pop $0
  ${EndIf}

  Delete "$SMPROGRAMS\iwi2200\$(SHORTCUT_DIAG).lnk"
  Delete "$SMPROGRAMS\iwi2200\$(SHORTCUT_LOGS).lnk"
  Delete "$SMPROGRAMS\iwi2200\$(SHORTCUT_REPORT).lnk"
  Delete "$SMPROGRAMS\iwi2200\$(SHORTCUT_UNINST).lnk"
  RMDir "$SMPROGRAMS\iwi2200"

  Delete "$INSTDIR\iwi2200.sys"
  Delete "$INSTDIR\iwi2200.inf"
  Delete "$INSTDIR\iwi2200-diag.exe"
  Delete "$INSTDIR\iwi2200-bind.exe"
  Delete "$INSTDIR\iwi2200-uninstall.exe"
  Delete "$INSTDIR\iwi2200-report.exe"
  Delete "$INSTDIR\iwi2200-rootdev.exe"
  Delete "$INSTDIR\README-INSTALL.txt"
  Delete "$INSTDIR\iwi2200-test.crt"
  Delete "$INSTDIR\collect-logs.bat"
  Delete "$INSTDIR\diagnostics.bat"
  Delete "$INSTDIR\uninstall.bat"
  Delete "$INSTDIR\diag.txt"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"

  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\iwi2200"
  DeleteRegKey HKLM "Software\iwi2200"

  MessageBox MB_OK|MB_ICONINFORMATION "$(MSG_UNINSTALL_OK)"
SectionEnd
