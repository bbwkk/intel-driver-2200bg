# Чек-лист оператора — этап 1 (Acer Aspire 1640, Windows 7 x86)

Цель этапа 1: убедиться, что драйвер **загружается**, маппит BAR0, сбрасывает
чип, читает реальный MAC из EEPROM и пишет его в лог и ключ службы, после чего
освобождает BAR0. Адаптер при этом всё ещё остаётся выключенным: «Код 10» в
Диспетчере устройств — ожидаемый результат. **Wi-Fi на этапе 1 не работает.**

> [!NOTE]
> Версия **0.2.0** на реальном Acer дала `Stage 1 result: bar-too-small`
> (`BAR0 length = 0x1000`). Это исправлено в **0.2.1**: BAR0 — 4 КиБ, а
> EEPROM читается через косвенное окно `IWI_CSR_INDIRECT_ADDR/DATA`. Нужно
> ставить именно `iwi2200-setup-0.2.1.exe`.

> [!IMPORTANT]
> **Нужен работающий Wi-Fi прямо сейчас?** Поставьте официальный
> Microsoft/Intel-драйвер 9.1.2.10 (`NETw2v32`) по инструкции
> [OFFICIAL_DRIVER_WIN7.md](OFFICIAL_DRIVER_WIN7.md). Драйвер `iwi2200`
> заменяет его на адаптере; после теста официальный пакет нужно поставить
> заново.

## 0. Что понадобится

* Acer Aspire 1640 с Windows 7 x86 и картой 2200BG.
* Установщик `iwi2200-setup-0.2.1.exe` из раздела Releases (или папка `dist/`
  из свежей сборки). Внутри уже есть `iwi2200.sys`, `iwi2200.inf`,
  `iwi2200-diag.exe`, `iwi2200-bind.exe`, `iwi2200-uninstall.exe`,
  `iwi2200-report.exe`, `iwi2200-rootdev.exe`, `collect-logs.bat`,
  `diagnostics.bat`, `README-INSTALL.txt`.
* Официальный драйвер `NETw2v32` из Microsoft Update Catalog — на случай
  возврата Wi-Fi.
* **DebugView 4.81** (не 5.x: новые сборки требуют Windows 8+ API-set DLL и на
  Windows 7 не запускаются). Он необязателен: результат этапа 1 теперь виден
  в `iwi2200-diag.exe` и в отчёте.

## 1. Установка

1. Скопировать `iwi2200-setup-0.2.1.exe` на ноутбук, например в `C:\iwi2200`,
   и запустить.
2. Выбрать язык, прочитать предупреждение, оставить включёнными
   «Enable test signing» и «Run the diagnostic tool», нажать Next.
   Установщик копирует файлы в `C:\Program Files\iwi2200`, включает
   `TESTSIGNING`, выполняет `pnputil -a iwi2200.inf`, принудительно привязывает
   пакет к `PCI\VEN_8086&DEV_4220` через `iwi2200-bind.exe`, создаёт ярлыки в
   меню «Пуск» и запись в «Программах и компонентах».
3. При вопросе Windows о неподписанном драйвере выбрать
   «Install this driver software anyway». Перезагрузить машину.

> Тихая установка: `iwi2200-setup-0.2.1.exe /S`. Если при `pnputil` появится
> запрос подтверждения неподписанного драйвера, его всё равно нужно подтвердить.
> Если setup.exe недоступен или привязка не удалась: `install.bat` от
> администратора либо ручной путь через Диспетчер устройств → «Обновить
> драйвер» → «Установить с диска» → `iwi2200.inf`.

## 2. Проверка этапа 1

1. Запустить `iwi2200-diag.exe` или ярлык **«Диагностика»** в меню «Пуск».
   В отчёте должны быть:

   ```text
   [3a] Driver entry marker
     DriverEntry ran        yes
     Interface version      0x00060014
     NDIS registered        yes
     NDIS register status   0x00000000
     Build stage            stage1-eeprom

   [3b] Stage 1 hardware probe
     Stage 1 result         ok
     EEPROM MAC             00:11:22:33:44:55
     BAR0 length            0x... (..... bytes)
   ```

   `Stage 1 result: ok` и **реальный MAC адаптера** — главный критерий этапа 1.
   MAC можно сверить с наклейкой на карте или с `ipconfig /all`/свойствами
   адаптера, когда на нём стоял официальный драйвер.
2. Если `Stage 1 result` не `ok`, пришлите отчёт: в нём будет одна из причин:

   | Результат | Что означает |
   | --- | --- |
   | `no-resources` | NDIS не вернул translated resources |
   | `no-memory-bar` | в ресурсах нет памяти BAR0 |
   | `bar-too-small` | окно BAR0 меньше 0x00300044 (EEPROM) |
   | `map-failed` | не удалось вызвать `NdisMMapIoSpace` |
   | `reset-clock-timeout` | чип не выставил `IWI_CTL_CLOCK_READY` |
   | `reset-failed` | ошибка валидации регистров/сброса |
   | `mac-read-failed` | ошибка чтения EEPROM |
   | `bad-mac` | MAC нулевой/FF/ multicast — скорее всего, EEPROM прочитан неверно |

3. При желании запустите DebugView 4.81 (Capture Kernel + Enable Verbose
   Kernel Output) и перезапустите адаптер в Диспетчере устройств. В логе
   должна быть строка:

   ```text
   [IWI2200] [info] MAC = 00:11:22:33:44:55
   ```

4. Устройство по-прежнему должно показывать **код 10**: после чтения MAC
   `MiniportInitializeEx` намеренно возвращает отказ. Сети Wi-Fi не
   сканируются.

## 3. Что прислать разработчику

Предпочтительный способ — **один файл**:

1. Запустить `iwi2200-report.exe` (ярлык **«Собрать отчёт (один zip)»** в меню
   «Пуск» или файл в `C:\Program Files\iwi2200`).
2. Рядом с инструментом (или на Рабочем столе, если папка Program Files
   недоступна для записи) появится `iwi2200-report-YYYYMMDD-HHMMSS.zip`.
3. Прислать этот zip. Внутри: `diag.txt` с блоками `[3a]`/`[3b]`,
   `bugchecks.txt`, `system-errors.txt`, `pnputil.txt`, `driverquery.txt`,
   `service.txt`, `sc-start.txt`, `pnp-devices.txt`, `systeminfo.txt`,
   `bcdedit.txt`, `setupapi.dev.log` (последние 400 КиБ) и `report-info.txt`.

Альтернатива: папка из `collect-logs.bat`.

Если после обновления был BSOD — дополнительно `C:\Windows\Minidump\*.dmp`
(или `C:\Windows\MEMORY.DMP`) и вывод `!analyze -v`.

## 4. Откат и возврат Wi-Fi

1. Запустить ярлык **«Удалить драйвер iwi2200»** в меню «Пуск» (или
   `C:\Program Files\iwi2200\uninstall.exe`, либо `uninstall.bat` от
   администратора): удаляется пакет `oem*.inf` с `iwi2200.sys` и служба
   `iwi2200`. Официальный `NETw2v32` не трогается.
2. `bcdedit /set testsigning off` и перезагрузка.
3. Если нужен Wi-Fi, установите официальный драйвер 9.1.2.10 из каталога
   Microsoft по [OFFICIAL_DRIVER_WIN7.md](OFFICIAL_DRIVER_WIN7.md).
