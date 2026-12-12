<div align="center">
  <img src="docs/assets/logo.svg" width="96" height="96" alt="Intel PRO/Wireless 2200BG">
  <h1>iwi2200</h1>
  <p><em>NDIS 6.20 Native 802.11 driver for Intel PRO/Wireless 2200BG · Windows 7–11 x86/x64</em></p>

  [![License](https://img.shields.io/badge/license-MIT-blue?style=flat-square)](LICENSE)
  [![Platform](https://img.shields.io/badge/platform-Windows%207%E2%80%9311%20x86%2Fx64-0078d4?style=flat-square)](#поддерживаемое-железо)
  [![NDIS](https://img.shields.io/badge/NDIS-6.20%20Native%20802.11-2b6cb0?style=flat-square)](#почему-собственный-заголовок-ndis)
  [![Stage](https://img.shields.io/badge/stage-0%20of%206-718096?style=flat-square)](#статус)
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

> [!IMPORTANT]
> Это **этап 0**: каркас NDIS 6.20, INF, сборка, тесты и карта регистров.
> Драйвер регистрируется в NDIS и пишет в `DbgView`, но **намеренно не трогает
> железо**: `MiniportInitializeEx` возвращает `NDIS_STATUS_NOT_SUPPORTED`, и
> Диспетчер устройств покажет «Код 10». MMIO, DMA и прошивки в этом бинарнике
> нет, поэтому уронить систему он не может. Дальнейшие этапы — в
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
- **Сборка без libc** — собственный форматтер, `memset/memcpy/memmove`, PE
  native subsystem, `-Wall -Wextra -Werror` на обеих архитектурах.
- **Воспроизводимый тулчейн без root** — `build/bootstrap_toolchain.sh`
  разворачивает gcc/MinGW из deb-пакетов в `.toolchain/`, если в системе нет
  компиляторов (как в песочнице CI).
- **INF-линтер и диагностика** — проверка структуры пакета, HwID, службы и
  NDIS-ключей; `iwi2200-diag.exe` показывает адаптер, службу, код проблемы и
  версию драйвера на целевой машине.

## Статус

| Этап | Содержание | Состояние |
| --- | --- | --- |
| 0 | Тулчейн, каркас NDIS 6.20, INF, карта регистров, сборка/тесты | Готов (проверка на железе — за оператором) |
| 1 | PCI BAR0, сброс чипа, чтение MAC из EEPROM | Не начат |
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
                     gcc-mingw-w64-x86-64 python3

# если компиляторов нет и нет root (например, в песочнице CI)
./build/bootstrap_toolchain.sh

# обязательный контур проверки
./build/build_and_test.sh
```

Готовая сборка этапа 0 лежит в
[Releases](https://github.com/bbwkk/intel-driver-2200bg/releases/tag/v0.1.0)
(`iwi2200-0.1.0-stage0.zip`).

Скрипт прогоняет тесты, кросс-компилирует драйвер под x86 и x64, проверяет PE
(подсистема, машина, импорты), собирает вариант с отключённой регистрацией,
сверяет карту регистров, линтит INF и упаковывает `dist/`:

```text
dist/
├── iwi2200.sys             NDIS 6.20 miniport, Windows 7 x86
├── iwi2200-x64.sys         x64 сборка (проверка переносимости)
├── iwi2200.inf             установка, PCI\VEN_8086&DEV_4220
├── iwi2200-diag.exe        диагностика на целевой машине
├── install.bat             установка (от администратора)
├── uninstall.bat           удаление
├── collect-logs.bat        сбор логов, BugCheck и DebugView
├── iwi2200-ndis620-0.1.0.0.tar.gz
└── README-INSTALL.txt
```

### Контур проверки

| Шаг | Что проверяется |
| --- | --- |
| Юнит-тесты | `src/common/` под ASan/UBSan, 91 проверка |
| ABI-тест | размеры/смещения NDIS-структур, `NET_LUID`, коды статусов |
| Кросс-сборка x86 | PE32 native, `-Wall -Wextra -Werror`, импорты `ndis.sys`/`ntoskrnl.exe` |
| Кросс-сборка x64 | PE32+ native, те же проверки |
| Вариант без регистрации | сборка с `IWI2200_NDIS_REGISTER=0` (аварийный путь) |
| Регистры | 172 константы против `docs/reference/iwi/if_iwireg.h` |
| INF | `inf/inf_lint.py --strict` |
| Упаковка | `dist/` + `sha256sums.txt` + архив |

## Установка на целевую машину

1. Скопировать содержимое `dist/` на машину с 2200BG (эталон — Acer 1640).
2. ПКМ по `install.bat` → **«Запуск от имени администратора»**: включает
   `TESTSIGNING` и выполняет `pnputil -i -a iwi2200.inf`.
3. Перезагрузить машину, запустить `dbgview.exe` (Capture Kernel + Verbose) и
   дать устройству стартовать.

Вручную то же самое:

```cmd
bcdedit /set testsigning on
pnputil -i -a iwi2200.inf
```

> [!WARNING]
> Сборка не подписана (в песочнице нет `osslsigncode`). Дополнительно может
> понадобиться пункт F8 «Disable Driver Signature Enforcement». Удаление —
> `uninstall.bat` от администратора.

## Диагностика

- `iwi2200-diag.exe` — адаптер `VEN_8086&DEV_4220`, привязанный драйвер и его
  версия, код проблемы устройства, состояние службы `iwi2200`, файл
  `iwi2200.sys`.
- `collect-logs.bat` — складывает в папку с меткой времени `systeminfo`,
  `bcdedit`, события BugCheck (Event ID 1001), `pnputil`, `driverquery`,
  конфигурацию службы и вывод diag-утилиты; если рядом лежит `dbgview.exe` —
  снимает и лог `DbgPrint`.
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
- **`src/hal`** — только данные и чистые функции: регистры, команды, дескрипторы.
  Логика доступа к железу появится на этапе 1 вместе с `NdisMMapIoSpace`.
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
src/hal/       карта регистров 2200BG (iwi(4)), header-only
src/fw/        загрузчик прошивки (этап 2)
inf/           iwi2200.inf + inf_lint.py
tests/         нативные тесты (ASan/UBSan) и framework
tools/         iwi2200_diag.c, pe_check.py, verify_regs.py, ndis_abi_check.py
build/         build_and_test.sh, bootstrap_toolchain.sh
scripts/windows/ install.bat, uninstall.bat, collect-logs.bat
docs/          HANDOFF.md, TEST_CHECKLIST.md, NDIS_ABI.md, reference/
```

## Тесты

```text
$ ./build/build_and_test.sh
==> unit tests (ASan + UBSan)
    91 assertions, 0 failures
==> cross compile driver (x86, Windows 7)
    build/sys_x86/iwi2200.sys: x86, subsystem native, 2 import(s): ndis.sys, ntoskrnl.exe
==> cross compile driver (x64, portability check)
    build/sys_x64/iwi2200.sys: x64, subsystem native, 2 import(s): ndis.sys, ntoskrnl.exe
==> register map cross-check against iwi(4)
    172 constants verified, 0 mismatch(es)
==> INF lint
iwi2200.inf: OK (0 warning(s))
BUILD AND TEST OK
```

## Документация

Документация в `docs/` — на русском; README и описания релизов двуязычные, английский основной.

- [docs/HANDOFF.md](docs/HANDOFF.md) — статус, решения, ограничения, следующий шаг.
- [docs/TEST_CHECKLIST.md](docs/TEST_CHECKLIST.md) — что проверить на Aspire 1640
  и какие логи вернуть.
- [docs/NDIS_ABI.md](docs/NDIS_ABI.md) — что и как сверено с WDK.
- [docs/reference/NOTES.md](docs/reference/NOTES.md) — происхождение и sha256
  справочных выдержек из `iwi(4)`.

## Ограничения

- Железо не используется: нет BAR0, EEPROM, прошивки, прерываний и колец.
- OID-запросы отвечают `NDIS_STATUS_NOT_SUPPORTED`; `WlanSvc` не увидит адаптер.
- ABI NDIS подтверждён сверкой с заголовками, но не загрузкой на Windows —
  первый тест на ноутбуке это проверяет (`docs/TEST_CHECKLIST.md`, §2).
- `iwi2200.inf` рассчитан на `testsigning`; подпись в Linux не выполнялась.

Проект распространяется по лицензии MIT — текст в [LICENSE](LICENSE).
Регистровая карта `src/hal/iwi_regs.h` и справочные выдержки в
`docs/reference/iwi/` — BSD-2-Clause, © Damien Bergamini (см.
[docs/reference/NOTES.md](docs/reference/NOTES.md)).
