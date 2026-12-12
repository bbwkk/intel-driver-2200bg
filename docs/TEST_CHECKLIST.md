# Чек-лист оператора — этап 0 (Acer Aspire 1640, Windows 7 x86)

Цель этапа 0: убедиться, что пакет **устанавливается**, драйвер **загружается**
и пишет в `DbgView` строки `[IWI2200]`, и что **нет BSOD**. Железо на этом этапе
намеренно не используется, поэтому «Код 10» в Диспетчере устройств — ожидаемый
результат, а не ошибка.

## 0. Что понадобится

* Acer Aspire 1640 с Windows 7 x86 (эталонная машина).
* Пакет `iwi2200-0.1.0-stage0.zip` из
  [Releases](https://github.com/bbwkk/intel-driver-2200bg/releases/tag/v0.1.0)
  (или папка `dist/` из свежей сборки): внутри `iwi2200.sys`, `iwi2200.inf`,
  `iwi2200-diag.exe`, `install.bat`, `uninstall.bat`, `collect-logs.bat`,
  `README-INSTALL.txt`.
* [DebugView](https://learn.microsoft.com/sysinternals/downloads/debugview) —
  положить `dbgview.exe` рядом с `collect-logs.bat`.

## 1. Установка

1. Скопировать `dist/` на ноутбук, например в `C:\iwi2200`.
2. ПКМ по `install.bat` → **«Запуск от имени администратора»**.
   Скрипт включает `TESTSIGNING` и выполняет `pnputil -i -a iwi2200.inf`.
   Сборка не подписана, поэтому может понадобиться пункт F8
   «Disable Driver Signature Enforcement» при загрузке.
3. Перезагрузить машину.

## 2. Проверка, что драйвер вообще загрузился

1. Запустить `dbgview.exe` от администратора.
2. В меню **Capture** включить:
   * `Capture Kernel` (Ctrl+K),
   * `Enable Verbose Kernel Output` (Ctrl+V).
3. Открыть Диспетчер устройств → «Сетевые адаптеры» → **Intel PRO/Wireless
   2200BG** → «Обновить драйвер» → «Выполнить поиск вручную» → «Выбрать из
   списка» → **Intel PRO/Wireless 2200BG (NDIS 6.20)**.
4. В `DbgView` должны появиться строки (порядок и точный текст):

```text
[IWI2200] [info] DriverEntry: Intel PRO/Wireless 2200BG, NDIS 6.20, build ...
[IWI2200] [info]   interface: Native 802.11 (ExtSTA), PCI\VEN_8086&DEV_4220
[IWI2200] [info]   characteristics: type=0x8a rev=2 size=80 (80 bytes)
[IWI2200] [info] NdisMRegisterMiniportDriver: success (handle=...)
[IWI2200] [info] MiniportInitializeEx: handle=... init-params=...
[IWI2200] [info]   init: header type=0x81 rev=1 size=... flags=0x00000000
[IWI2200] [info]   init: ifIndex=N netLuid=0x...
[IWI2200] [warn]   hardware layer not implemented in Stage 0 - adapter stays down
```

> [!IMPORTANT]
> `type=0x8a rev=2` — это и есть проверка того, что ABI NDIS 6.20 собран
> правильно. Если вместо `success` стоит
> `NdisMRegisterMiniportDriver failed: NDIS_STATUS_BAD_CHARACTERISTICS`,
> пришлите лог: это единственное место, где наш рукописный заголовок может
> разойтись с реальным NDIS.

## 3. Ожидаемое состояние устройства

* Диспетчер устройств: устройство с жёлтым значком, **Код 10** или **Код 28**
  (зависит от того, как Windows обработает неудачный старт).
* `iwi2200-diag.exe` покажет адаптер, службу `iwi2200` и версию `.sys`.
* Сети Wi-Fi не сканируются, подключения нет — это этап 3–4.

## 4. Что прислать разработчику

1. Папку, созданную `collect-logs.bat` (внутри: `systeminfo.txt`,
   `bcdedit.txt`, `bugchecks.txt`, `pnputil.txt`, `service.txt`, `diag.txt`,
   `dbgview.log`).
2. Скриншот Диспетчера устройств со свойствами адаптера (вкладка «Драйвер» и
   «Сведения» → «Код проблемы»).
3. Одна строка из `DbgView`: есть ли `NdisMRegisterMiniportDriver: success`.
4. Если была перезагрузка/BSOD — `C:\Windows\Minidump\*.dmp` и вывод
   `!analyze -v` (если есть чем открыть).

Сложить всё в `logs/` репозитория (файлы логов в git не попадают, см.
`.gitignore`) и сообщить о результате — по нему будет написан регрессионный
тест и начнётся этап 1.

## 5. Откат

`uninstall.bat` от администратора удаляет пакет `oem*.inf` с `iwi2200.sys` и
службу `iwi2200`. Затем `bcdedit /set testsigning off` и перезагрузка.
