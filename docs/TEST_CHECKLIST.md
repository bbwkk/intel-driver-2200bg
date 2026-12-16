# Чек-лист оператора — этап 0 (Acer Aspire 1640, Windows 7 x86)

Цель этапа 0: убедиться, что пакет **устанавливается**, образ `.sys`
**загружается**, `DriverEntry` **выполняется** и оставляет метку, а BSOD нет.
Железо на этом этапе намеренно не используется, поэтому «Код 10» в
Диспетчере устройств — ожидаемый результат, а не ошибка.

> [!IMPORTANT]
> **Нужен работающий Wi-Fi прямо сейчас?** Собственный драйвер этапа 0 его не
> даёт. Поставьте официальный Microsoft/Intel-драйвер 9.1.2.10 (`NETw2v32`) по
> инструкции [OFFICIAL_DRIVER_WIN7.md](OFFICIAL_DRIVER_WIN7.md). Тест ниже
> нужен только для разработки `iwi2200` и **заменит** драйвер адаптера.

## 0. Что понадобится

* Acer Aspire 1640 с Windows 7 x86.
* Установщик `iwi2200-setup-0.1.2.exe` из раздела Releases (или папка `dist/`
  из свежей сборки). Внутри него уже есть `iwi2200.sys`, `iwi2200.inf`,
  `iwi2200-diag.exe`, `iwi2200-bind.exe`, `iwi2200-uninstall.exe`,
  `iwi2200-rootdev.exe`, `collect-logs.bat`, `diagnostics.bat`,
  `README-INSTALL.txt`.
* Драйвер `NETw2v32` из Microsoft Update Catalog — на случай возврата Wi-Fi.
* **DebugView 4.81** (не 5.x: новые сборки требуют Windows 8+ API-set DLL и на
  Windows 7 не запускаются). Он необязателен: основная проверка теперь идёт
  через метку в реестре и `iwi2200-diag.exe`.

## 1. Установка

1. Скопировать `iwi2200-setup-0.1.2.exe` на ноутбук, например в `C:\iwi2200`,
   и запустить двойным щелчком.
2. Выбрать язык, прочитать предупреждение этапа 0, оставить включёнными
   «Enable test signing» и «Run the diagnostic tool», нажать Next.
   Установщик:
   * копирует файлы в `C:\Program Files\iwi2200`;
   * включает `TESTSIGNING` в `bcdedit`;
   * добавляет сертификат `iwi2200-test.crt`, если он есть в пакете;
   * выполняет `pnputil -a iwi2200.inf` (staging);
   * запускает `iwi2200-bind.exe`, который принудительно привязывает пакет к
     `PCI\VEN_8086&DEV_4220` через `UpdateDriverForPlugAndPlayDevices`;
   * создаёт ярлыки в меню «Пуск» и запись в «Программах и компонентах».

   Установщик **заменяет** уже установленный драйвер адаптера, в том числе
   рабочий `NETw2v32`. Если старый драйвер нужен — сначала сохраните его
   пакет или убедитесь, что сможете снова скачать его из каталога Microsoft.
   При вопросе Windows о неподписанном драйвере выберите
   «Install this driver software anyway».
3. Перезагрузить машину.

> Тихая установка: `iwi2200-setup-0.1.2.exe /S`. Если setup.exe недоступен
> или привязка не удалась, используйте `install.bat` либо ручной путь:
> Диспетчер устройств → **Intel PRO/Wireless 2200BG** → «Обновить драйвер» →
> «Выполнить поиск на этом компьютере» → «Выбрать драйвер из списка» →
> «Установить с диска» → `iwi2200.inf` → «Install this driver software anyway».
> Раньше использовался `pnputil -i -a`, но неподписанный пакет проигрывает по
> рангу подписанному драйверу Intel, поэтому теперь используется явная
> привязка через `iwi2200-bind.exe` (тот же API, что у `devcon update`).

## 2. Проверка, что драйвер загрузился

1. Запустить `iwi2200-diag.exe` (от администратора не обязательно, но с ним
   видно больше). В отчёте должен быть блок:

   ```text
   [3a] Driver entry marker
     DriverEntry ran        yes
     Interface version      0x00060014
     NDIS registered        yes
     NDIS register status   0x00000000
     Build stage            stage0-skeleton
   ```

   `Iwi2200DriverEntryRan = 1` означает, что ядро Windows загрузило
   `iwi2200.sys` и вызвало `DriverEntry`. Это главный критерий этапа 0.
2. Если метки нет, посмотрите код проблемы устройства и выполните в cmd от
   администратора:

   ```cmd
   sc start iwi2200
   ```

   Код 39 / ошибка 127 означают, что образ не загрузился (подпись, формат или
   импорт); пришлите лог. Код 10 означает, что образ загрузился и
   `DriverEntry` отработал, а `MiniportInitializeEx` штатно вернул отказ —
   это ожидаемо для этапа 0.
3. При желании запустите DebugView 4.81 (Capture Kernel + Enable Verbose
   Kernel Output) и включите адаптер в Диспетчере устройств. В логе должны
   быть строки:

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

   Если вместо `success` написано
   `NdisMRegisterMiniportDriver failed: NDIS_STATUS_BAD_CHARACTERISTICS`,
   пришлите лог: это единственное место, где рукописный NDIS-заголовок может
   разойтись с реальным NDIS.

## 3. Ожидаемое состояние устройства

* Диспетчер устройств: жёлтый значок, **Код 10** или **Код 28** (зависит от
  того, как Windows обработает неудачный старт).
* `iwi2200-diag.exe` показывает адаптер, службу `iwi2200`, версию `.sys` и
  метку `DriverEntry`.
* Сети Wi-Fi не сканируются, подключения нет — это этапы 3–4.

## 4. Что прислать разработчику

1. Папку, созданную `collect-logs.bat` (внутри: `systeminfo.txt`,
   `bcdedit.txt`, `bugchecks.txt`, `pnputil.txt`, `service.txt`, `diag.txt`,
   `sc-start.txt`, `setupapi.dev.log`, `dbgview.log` при наличии DebugView 4.81).
2. Скриншот Диспетчера устройств со свойствами адаптера (вкладки «Драйвер» и
   «Сведения» → «Код проблемы»).
3. Строку из блока `[3a] Driver entry marker`: есть ли `DriverEntry ran: yes`.
4. Если была перезагрузка/BSOD — `C:\Windows\Minidump\*.dmp` и вывод
   `!analyze -v` (если есть чем открыть).

Сложить всё в `logs/` репозитория (файлы логов в git не попадают, см.
`.gitignore`) и сообщить о результате — по нему будет написан регрессионный
тест и начнётся этап 1.

## 5. Откат и возврат Wi-Fi

1. Запустить ярлык **«Удалить драйвер iwi2200»** в меню «Пуск» (или
   `C:\Program Files\iwi2200\uninstall.exe`, либо `uninstall.bat` от
   администратора): удаляется пакет `oem*.inf` с `iwi2200.sys` и служба
   `iwi2200`. Официальный `NETw2v32` не трогается.
2. `bcdedit /set testsigning off` и перезагрузка.
3. Если нужен Wi-Fi, установите официальный драйвер 9.1.2.10 из каталога
   Microsoft по [OFFICIAL_DRIVER_WIN7.md](OFFICIAL_DRIVER_WIN7.md).
