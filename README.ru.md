<div align="center">
  <img src="docs/assets/logo.svg" width="96" height="96" alt="Intel PRO/Wireless 2200BG">
  <h1>iwi2200</h1>
  <p><em>NDIS 6.20 Native 802.11 driver for Intel PRO/Wireless 2200BG · Windows 7–11 x86/x64</em></p>

  [![License](https://img.shields.io/badge/license-MIT-blue?style=flat-square)](LICENSE)
  [![Platform](https://img.shields.io/badge/platform-Windows%207%E2%80%9311%20x86%2Fx64-0078d4?style=flat-square)](#поддерживаемое-железо)
  [![NDIS](https://img.shields.io/badge/NDIS-6.20%20Native%20802.11-2b6cb0?style=flat-square)](#почему-собственный-заголовок-ndis)
  [![Stage](https://img.shields.io/badge/stage-1%20of%206-718096?style=flat-square)](#статус)
  [![Release](https://img.shields.io/github/v/release/bbwkk/intel-driver-2200bg?include_prereleases&style=flat-square)](https://github.com/bbwkk/intel-driver-2200bg/releases)

  [English](README.md) · **Русский**

  [Возможности](#возможности) · [Сборка](#быстрый-старт) · [Установка](#установка-на-целевую-машину) · [Диагностика](#диагностика) · [Архитектура](#архитектура) · [Документация](#документация)
</div>

Драйвер Wi-Fi для **Intel PRO/Wireless 2200BG** (`PCI\VEN_8086&DEV_4220`) —
FullMAC-адаптера поколения Centrino. Верхний слой — NDIS 6.20 Native 802.11
(ExtSTA) для Windows 7–11, нижний — HAL по карте регистров открытого драйвера
`iwi(4)` из OpenBSD/FreeBSD. Разрабатывается в Linux: логика и юнит-тесты
собираются нативно с ASan/UBSan, драйвер кросс-компилируется MinGW-w64 под x86
и x64.

> Эталонная машина для проверки на реальном железе — Acer Aspire 1640 с
> Windows 7 x86; сам проект ни к какой машине не привязан.

> [!CAUTION]
> **Нужен работающий Wi-Fi прямо сейчас?** Используйте официальный
> Microsoft/Intel-драйвер 9.1.2.10 (`NETw2v32`) из Microsoft Update Catalog —
> инструкция и хеши в [docs/OFFICIAL_DRIVER_WIN7.md](docs/OFFICIAL_DRIVER_WIN7.md).
> Этот репозиторий всё ещё на этапе 1, Wi-Fi не поднимает, а его установщик
> принудительно заменяет драйвер на адаптере, включая рабочий Intel.

> [!IMPORTANT]
> Это **этап 1**: каркас NDIS 6.20 этапа 0 плюс аппаратная проверка только на
> чтение. `MiniportInitializeEx` маппит BAR0, сбрасывает 2200BG, читает MAC из
> последовательной EEPROM, пишет его в лог `[IWI2200] [info] MAC = ...` и в
> ключ службы, после чего освобождает BAR0. Драйвер по-прежнему возвращает
> `NDIS_STATUS_NOT_SUPPORTED` (в Диспетчере устройств «Код 10»); DMA, прошивки
> и автомата 802.11 ещё нет, поэтому Wi-Fi не работает. Дальнейшие этапы — в
> [docs/HANDOFF.md](docs/HANDOFF.md).

## Поддерживаемое железо

| PCI ID | Устройство | Заметки |
| --- | --- | --- |
| `PCI\VEN_8086&DEV_4220` | Intel PRO/Wireless 2200BG | единственный HwID в INF, обе архитектуры |
| `PCI\VEN_8086&DEV_4223/4224` | Intel PRO/Wireless 2915ABG | **не поддерживается** намеренно, другой чип |
| `PCI\VEN_8086&DEV_1043` | Intel PRO/Wireless 3945ABG | **не поддерживается**, требуется `iwlwifi`-класс драйвера |

Список HwID хранится в [src/hal/iwi_regs.h](src/hal/iwi_regs.h) рядом с
регистрами чипа; его же проверяет линтер INF, поэтому `.inf` и код не могут
разъехаться.

## Возможности

- **Каркас NDIS 6.20 с нуля** — `DriverEntry`, регистрация минипорта, все
  обязательные коллбеки (`InitializeEx`, `HaltEx`, `Pause`, `Restart`, OID,
  send/return, PnP, shutdown) — без WDK, кросс-компиляцией из Linux.
- **Рукописный, но проверенный ABI** — `src/ndis/ndis_compat.h` сверен с
  заголовками WDK 10.0.26100 тремя независимыми способами: `_Static_assert` в
  коде, host-тест под ASan и `tools/ndis_abi_check.py` против реального дерева
  WDK. Таблица значений — в [docs/NDIS_ABI.md](docs/NDIS_ABI.md).
- **Карта регистров по источникам** — 174 константы BAR0 (CSR, кольца, команды,
  EEPROM, дескрипторы) взяты из FreeBSD `if_iwireg.h`; 172 из них машинно
  сверяются при каждой сборке скриптом `tools/verify_regs.py`, включая размеры
  и смещения packed-структур.
- **Логирование, пригодное для удалённой отладки** — префикс `[IWI2200]`,
  `DbgPrintEx(DPFLTR_IHVNETWORK_ID, ...)`, кольцо последних 32 строк и дамп
  истории при halt/сбросе.
- **Проверка загрузки без DebugView** — `DriverEntry` пишет
  `Iwi2200DriverEntryRan`, `Iwi2200BuildStage` и статус регистрации в NDIS в
  ключ службы; `iwi2200-diag.exe` показывает их в блоке
  `[3a] Driver entry marker`. Этап 1 добавляет `Iwi2200Stage1Result`,
  `Iwi2200Bar0Length` и `Iwi2200Mac` в блоке
  `[3b] Stage 1 hardware probe`. Это важно, потому что DebugView 5.x не
  запускается на Windows 7 (используйте DebugView 4.81 или метки реестра).
- **Сброс BAR0 и чтение MAC из EEPROM только на чтение** — `src/hal/iwi_hw.c`
  повторяет `iwi_reset()`/`iwi_read_prom_word()` из `iwi(4)`: остановка bus
  master, инициализация часов, soft-reset, очистка окна памяти NIC и
  побитовое чтение трёх слов MAC из EEPROM через косвенное окно
  `IWI_CSR_INDIRECT_ADDR/DATA` 4-килобайтного BAR0 (`0x00300040` — не прямой
  offset BAR0). Мок-регистры и EEPROM проверяют последовательность под
  ASan/UBSan (`tests/test_iwi_hw.c`).
- **Установка неподписанного пакета, которая действительно привязывает
  драйвер** — `iwi2200-bind.exe` вызывает
  `UpdateDriverForPlugAndPlayDevicesW(..., INSTALLFLAG_FORCE)` (тот же API,
  что у `devcon update`), поэтому пакет не проигрывает уже установленному
  подписанному драйверу. `scripts/bat_lint.py` защищает `.bat` от ловушек
  cmd.exe со скобками и перенаправлениями, найденных в проекте GMA 900.
- **Графический установщик NSIS, как у GMA 900** — выбор языка, страница
  параметров, переключатель тестовой подписи, принудительная привязка
  драйвера, ярлыки в меню «Пуск», запись в «Программах и компонентах»,
  нативный тихий деинсталлятор и режим `/S`. Проверка Win32 не даёт
  запустить x86-установщик на 64-битной Windows.
- **Сборка без libc** — собственный форматтер, `memset/memcpy/memmove`, PE
  native subsystem, `-Wall -Wextra -Werror` на обеих архитектурах.
- **Воспроизводимый тулчейн без root** — `build/bootstrap_toolchain.sh`
  разворачивает gcc/MinGW из deb-пакетов в `.toolchain/`, если в системе нет
  компиляторов (как в песочнице CI).
- **INF-линтер и диагностика** — проверка структуры пакета, HwID, службы и
  NDIS-ключей; `iwi2200-diag.exe` показывает адаптер, службу, код проблемы и
  версию драйвера на целевой машине.
- **Отчёт одним кликом, как у GMA 900** — `iwi2200-report.exe` запускает
  диагностику, собирает системные логи, BugCheck, службу, setupapi и метки
  этапа драйвера и упаковывает всё в один `iwi2200-report-*.zip` (без внешнего
  ZIP-архиватора; установщик добавляет ярлык в меню «Пуск»).

## Статус

| Этап | Содержание | Состояние |
| --- | --- | --- |
| 0 | Тулчейн, каркас NDIS 6.20, INF, карта регистров, сборка/тесты | Готов; подтверждён на Acer Aspire 1640 (Windows 7 SP1 x86), 16.12.2026 |
| 1 | PCI BAR0, сброс чипа, чтение MAC из EEPROM | Реализован; проверка на железе ожидается |
| 2 | Прошивка `ipw2200-bss.fw`, ISR/DPC, RF-kill | Не начат |
| 3 | Кольца DMA, сканирование, `OID_DOT11_ENUM_BSS_LIST` | Не начат |
| 4 | Ассоциация, TX/RX, DHCP | Не начат |
| 5 | WPA2-PSK (AES-CCMP), S3/D3, Driver Verifier | Не начат |
| 6 | Аудит x86_64 | Не начат |

Подробный чек-лист, принятые решения и следующий шаг — в
[docs/HANDOFF.md](docs/HANDOFF.md). Инструкция оператору для текущего этапа —
[docs/TEST_CHECKLIST.md](docs/TEST_CHECKLIST.md).

## Быстрый старт

Нужны Linux x86_64, `bash`, `python3` и MinGW-w64:

```sh
# Debian / Ubuntu
sudo apt-get install build-essential gcc-mingw-w64-i686 \
                     gcc-mingw-w64-x86-64 python3 nsis

# если компиляторов нет и нет root (например, в песочнице CI)
./build/bootstrap_toolchain.sh
# если makensis всё ещё отсутствует (ставится только NSIS, без компиляторов)
./build/bootstrap_nsis.sh

# обязательный контур проверки
./build/build_and_test.sh
```

Готовая сборка этапа 1 лежит в
[Releases](https://github.com/bbwkk/intel-driver-2200bg/releases/tag/v0.2.1)
(`iwi2200-setup-0.2.1.exe` и `iwi2200-0.2.1-stage1.zip`).

Скрипт прогоняет тесты, кросс-компилирует драйвер под x86 и x64, проверяет PE
(подсистема, машина, импорты), собирает вариант с отключённой регистрацией,
сверяет карту регистров, линтит INF и упаковывает `dist/`:

```text
dist/
├── iwi2200.sys             NDIS 6.20 miniport, Windows 7 x86
├── iwi2200-x64.sys         x64 сборка (проверка переносимости)
├── iwi2200.inf             установка, PCI\VEN_8086&DEV_4220
├── iwi2200-setup-0.2.1.exe графический установщик (NSIS)
├── iwi2200-diag.exe        диагностика на целевой машине
├── iwi2200-bind.exe        принудительная привязка INF к адаптеру 2200BG
├── iwi2200-uninstall.exe   нативный деинсталлятор для setup.exe
├── iwi2200-report.exe      отчёт одним кликом: diag + логи в одном zip
├── iwi2200-rootdev.exe     тестовое root-устройство (только для VM)
├── install.bat             установка скриптом
├── uninstall.bat           удаление
├── collect-logs.bat        сбор логов, BugCheck и DebugView
├── diagnostics.bat         диагностика с видимым окном консоли
├── iwi2200-ndis620-0.2.1.0.tar.gz
├── iwi2200-0.2.1-stage1.zip
└── README-INSTALL.txt
```

### Контур проверки

| Шаг | Что проверяется |
| --- | --- |
| Юнит-тесты | `src/common/` + `src/hal/iwi_hw.c` под ASan/UBSan, 124 проверки |
| ABI-тест | размеры/смещения NDIS-структур, `NET_LUID`, коды статусов |
| Кросс-сборка x86 | PE32 native, `-Wall -Wextra -Werror`, импорты `ndis.sys`/`ntoskrnl.exe`/`hal.dll` |
| Кросс-сборка x64 | PE32+ native, те же проверки |
| Вариант без регистрации | сборка с `IWI2200_NDIS_REGISTER=0` (аварийный путь) |
| Регистры | 172 константы против `docs/reference/iwi/if_iwireg.h` |
| INF | `inf/inf_lint.py --strict` |
| BAT-хелперы | `scripts/bat_lint.py` (4 файла) |
| Установщик | NSIS setup.exe + нативный `iwi2200-uninstall.exe` |
| Упаковка | `dist/` + `sha256sums.txt` + архив |

## Установка на целевую машину

1. Скопировать `iwi2200-setup-0.2.1.exe` на машину с 2200BG (эталон — Acer
   1640) и запустить. Установщик предлагает английский/русский интерфейс,
   включает `TESTSIGNING`, добавляет `iwi2200.inf` в хранилище и
   принудительно привязывает его через `iwi2200-bind.exe`, создаёт ярлыки в
   меню «Пуск» и запись в «Программах и компонентах». Пакет неподписанный и
   заменяет драйвер, уже привязанный к адаптеру, включая рабочий официальный
   Intel.
2. Ответить **«Установить этот драйвер, несмотря на предупреждение»**, когда
   Windows спросит о неподписанном драйвере, и перезагрузиться.
3. Запустить `iwi2200-diag.exe` или ярлык **«Диагностика»** в меню «Пуск»:
   в блоке `[3a] Driver entry marker` должно быть `DriverEntry ran: yes`, а в
   блоке `[3b] Stage 1 hardware probe` — `Stage 1 result: ok` и MAC из EEPROM.
   DebugView необязателен (версия 4.81 работает на Windows 7, текущая 5.x —
   нет).

Тихая установка и удаление:

```cmd
iwi2200-setup-0.2.1.exe /S
"C:\Program Files\iwi2200\uninstall.exe" /S
```

`/S` подавляет страницы мастера, но Windows всё равно может спросить
подтверждение неподписанного драйвера; при неудачной привязке появится
MessageBox.

Скриптовый установщик (`install.bat`) делает то же самое; ручные команды:

```cmd
bcdedit /set testsigning on
pnputil -a iwi2200.inf
iwi2200-bind.exe
```

> [!WARNING]
> Сборка не подписана (в песочнице нет `osslsigncode`). Дополнительно может
> понадобиться пункт F8 «Disable Driver Signature Enforcement». Удаление —
> ярлык **«Удалить драйвер iwi2200»** в меню «Пуск», `uninstall.exe` или
> `uninstall.bat`; ни один из них не удаляет официальный пакет Intel
> NETw2v32. Этап 1 не поднимает Wi-Fi.

## Диагностика

- `iwi2200-diag.exe` — адаптер `VEN_8086&DEV_4220`, привязанный драйвер и его
  версия, код проблемы устройства, состояние службы `iwi2200`, файл
  `iwi2200.sys`; блок `[3a] Driver entry marker` доказывает, что ядро
  загрузило образ и вызвало `DriverEntry`, а `[3b] Stage 1 hardware probe`
  показывает результат сброса/EEPROM, длину BAR0 и MAC.
- `iwi2200-report.exe` — **одним кликом**: запускает `iwi2200-diag.exe`,
  собирает те же системные данные, BugCheck, службу, драйверы и setupapi, что
  и `collect-logs.bat`, и упаковывает всё в
  `iwi2200-report-YYYYMMDD-HHMMSS.zip` (рядом с инструментом или на Рабочем
  столе, если папка инструмента только для чтения). Присылать нужно этот один
  zip; установщик добавляет для него ярлык в меню «Пуск».
- `collect-logs.bat` — складывает в папку с меткой времени `systeminfo`,
  `bcdedit`, события BugCheck (Event ID 1001), `pnputil`, `driverquery`,
  конфигурацию службы и вывод diag-утилиты, а также `sc start iwi2200` и
  `setupapi.dev.log`; если рядом лежит совместимый `dbgview.exe` (4.81) —
  снимает и лог `DbgPrint`. Работает с read-only флешки.
- Готовые логи кладутся в [logs/](logs/README.txt): сначала по ним пишется
  регрессионный тест, потом исправление.

> [!NOTE]
> Регистры Wi-Fi из user mode недоступны, поэтому состояние чипа печатает сам
> драйвер через `DbgPrintEx`, а `iwi2200-diag.exe` показывает установку и
> состояние устройства.

## Архитектура

```text
                    ┌────────────────────────────────────┐
   Windows 7–11     │  src/ndis/ (NDIS 6.20 miniport)    │
   nwifi.sys ─────► │  driver.c · ndis_compat.h          │
                    │         │  iwi_log / iwi_text      │
                    └─────────┼──────────────────────────┘
                              │ MMIO / delay / log
                    ┌─────────▼──────────────────────────┐
                    │  src/hal/ (регистры 2200BG)        │
                    │  iwi_regs.h ← if_iwireg.h (iwi(4)) │
                    │  iwi_hw.c  сброс + EEPROM          │
                    └─────────▲──────────────────────────┘
                              │ те же константы
                    ┌─────────┴──────────────────────────┐
                    │  tests/ + tools/verify_regs.py      │
                    │  ASan/UBSan, без железа             │
                    └────────────────────────────────────┘
```

- **`src/ndis`** — регистрация минипорта и коллбеки. IRQL-дисциплина из
  AGENTS.md: загрузка прошивки и файлы — `PASSIVE_LEVEL`, ISR только сбрасывает
  маску, кольца обрабатываются в DPC.
- **`src/hal`** — независимая от ОС аппаратная логика: карта регистров, сброс
  чипа и побитовое чтение EEPROM (`iwi_hw.c`). NDIS-слой передаёт callback'и
  MMIO и задержки, поэтому тот же код тестируется на мок-регистрах.
- **`src/common`** — то, что обязано работать и в ядре, и в тестах: форматтер,
  логирование с кольцом, форматирование MAC/hex/статусов.
- **`src/fw`** — загрузчик прошивки, этап 2 (пока только план в
  [src/fw/README.md](src/fw/README.md)).

### Почему собственный заголовок NDIS

WDK не компилируется GCC (`#error Compiler version not supported by Windows
DDK`), а MinGW-DDK заканчивается на NDIS 5.1 — там нет ни
`NDIS_MINIPORT_DRIVER_CHARACTERISTICS`, ни `NdisMRegisterMiniportDriver`. Поэтому
нужный срез NDIS 6.20 переписан в [src/ndis/ndis_compat.h](src/ndis/ndis_compat.h)
и сверен с реальными заголовками WDK; методика и таблица значений —
[docs/NDIS_ABI.md](docs/NDIS_ABI.md).

## Структура репозитория

```text
src/common/    форматтер, кольцо логов, имена статусов (C11, без ОС)
src/ndis/      DriverEntry, коллбеки, ndis_compat.h, импорт-библиотеки
src/hal/       карта регистров 2200BG, сброс + EEPROM (iwi_hw.c)
src/fw/        загрузчик прошивки (этап 2)
inf/           iwi2200.inf + inf_lint.py
tests/         нативные тесты (ASan/UBSan) и framework
tools/         iwi2200_diag.c, iwi2200_bind.c, iwi2200_uninstall.c,
               iwi2200_report.c, zipmini.h, iwi2200_rootdev.c, pe_check.py,
               verify_regs.py, ndis_abi_check.py
installer/     iwi2200.nsi (графический установщик NSIS)
build/         build_and_test.sh, bootstrap_toolchain.sh, bootstrap_nsis.sh
scripts/       bat_lint.py
scripts/windows/ install.bat, uninstall.bat, collect-logs.bat, diagnostics.bat
docs/          HANDOFF.md, TEST_CHECKLIST.md, OFFICIAL_DRIVER_WIN7.md,
               NDIS_ABI.md, reference/
```

## Тесты

```text
$ ./build/build_and_test.sh
==> unit tests (ASan + UBSan)
    124 assertions, 0 failures
==> cross compile driver (x86, Windows 7)
    build/sys_x86/iwi2200.sys: x86, subsystem native, 3 import(s): hal.dll, ndis.sys, ntoskrnl.exe
==> cross compile driver (x64, portability check)
    build/sys_x64/iwi2200.sys: x64, subsystem native, 3 import(s): hal.dll, ndis.sys, ntoskrnl.exe
==> register map cross-check against iwi(4)
    172 constants verified, 0 mismatch(es)
==> INF lint
iwi2200.inf: OK (0 warning(s))
==> batch helper lint
batch lint: 4 file(s) OK
==> build Windows installer (NSIS)
    installer: dist/iwi2200-setup-0.2.1.exe
BUILD AND TEST OK
```

## Документация

Документация в `docs/` — на русском; README и описания релизов двуязычные, английский основной.

- [docs/HANDOFF.md](docs/HANDOFF.md) — статус, решения, ограничения, следующий шаг.
- [docs/TEST_CHECKLIST.md](docs/TEST_CHECKLIST.md) — что проверить на Aspire 1640
  и какие логи вернуть.
- [docs/OFFICIAL_DRIVER_WIN7.md](docs/OFFICIAL_DRIVER_WIN7.md) — рабочий
  официальный Intel 9.1.2.10 для Windows 7 x86: хеши и установка.
- [docs/NDIS_ABI.md](docs/NDIS_ABI.md) — что и как сверено с WDK.
- [docs/reference/NOTES.md](docs/reference/NOTES.md) — происхождение и sha256
  справочных выдержек из `iwi(4)`.

## Ограничения

- Этап 1 только читает железо: сброс BAR0 и MAC из EEPROM. Прошивки,
  прерываний, DMA-колец и автомата 802.11 ещё нет.
- Аппаратный путь этапа 1 на реальном 2200BG на момент написания ещё не
  проверялся — это следующий тест на ноутбуке. В VM карты 2200BG нет, а
  root-enumerated устройство не доходит до `MiniportInitializeEx`.
- OID-запросы отвечают `NDIS_STATUS_NOT_SUPPORTED`; `WlanSvc` не увидит адаптер.
- ABI NDIS подтверждён загрузкой на Windows 7 в тесте этапа 0. Новые импорты
  этапа 1 (`NdisMMapIoSpace`/`NdisMGetDeviceProperty`) ещё ждут первой
  проверки загрузкой; см. `docs/TEST_CHECKLIST.md`.
- `iwi2200.inf` рассчитан на `testsigning`; подпись в Linux не выполнялась, и
  пока пакет не подписан, строка `CatalogFile` в INF намеренно отсутствует.
- Установка этого пакета заменяет уже установленный рабочий драйвер (например,
  официальный Intel 9.1.2.10 `NETw2v32`) на адаптере.

Проект распространяется по лицензии MIT — текст в [LICENSE](LICENSE).
Регистровая карта `src/hal/iwi_regs.h` и справочные выдержки в
`docs/reference/iwi/` — BSD-2-Clause, © Damien Bergamini (см.
[docs/reference/NOTES.md](docs/reference/NOTES.md)).
