# HANDOFF — состояние проекта для следующей сессии/модели

> Обновлено: 2026-12-16. Перед работой прочитать `AGENTS.md` (ТЗ) и этот файл,
> затем `git status` и `git log -n 5`.

## 1. Текущий этап

**Этап 0 — аудит тулчейна и скелет драйвера. Реализован и подтверждён на
реальном Acer Aspire 1640 (Windows 7 SP1 x86) по логам от 2026-12-16 22:51.
Следующий этап — 1 (PCI BAR0, сброс и EEPROM), ещё не начат.**

Сделано в рамках этапа:

* структура репозитория по §6 ТЗ (`src/{common,ndis,hal,fw}`, `inf/`, `build/`,
  `docs/`, `tests/`, `tools/`, `scripts/windows/`);
* воспроизводимый тулчейн без root (`build/bootstrap_toolchain.sh`) и
  отдельный rootless NSIS (`build/bootstrap_nsis.sh`);
* NDIS 6.20 каркас: `DriverEntry`, `MiniportInitializeEx`, `MiniportHaltEx` и
  все обязательные коллбеки, регистрация через
  `NdisMRegisterMiniportDriver()`;
* собственный слой совместимости NDIS 6.20 (`src/ndis/ndis_compat.h`), сверенный
  с реальными заголовками WDK (см. `docs/NDIS_ABI.md`);
* логирование `[IWI2200]` через `DbgPrintEx(DPFLTR_IHVNETWORK_ID, ...)` + кольцо
  последних 32 строк (для дампа при halt/зависании);
* карта регистров 2200BG по iwi(4) (`src/hal/iwi_regs.h`), 172 константы
  машинно сверены с `docs/reference/iwi/if_iwireg.h`;
* INF для NDIS 6.20 + линтер, упаковка `dist/`, диагностическая утилита;
* **графический NSIS-установщик** `iwi2200-setup-0.1.2.exe` по образцу
  установщика GMA 900: выбор языка, страница параметров, тестовая подпись,
  `pnputil -a`, принудительная привязка, ярлыки в «Пуск», запись в
  «Программах и компонентах», нативный деинсталлятор и режим `/S`.

В сессии 2026-12-16 (после изучения `bbwkk/intel-driver-gma900` и его
последнего релиза `v1.3.0-preview.41`):

* установка переведена на надёжную схему: `pnputil -a` + принудительная
  привязка `iwi2200-bind.exe` через `UpdateDriverForPlugAndPlayDevicesW`
  (`INSTALLFLAG_FORCE`) — без неё неподписанный пакет проигрывает подписанному
  Intel-драйверу по рангу;
* `DriverEntry` пишет метку в ключ службы (`Iwi2200DriverEntryRan`,
  `Iwi2200BuildStage`, `Iwi2200NdisRegistered`,
  `Iwi2200NdisRegisterStatus`); `iwi2200-diag.exe` выводит её в блоке
  `[3a] Driver entry marker`. Это позволяет проверить загрузку образа без
  DebugView, современная версия которого не работает на Windows 7;
* `inf/iwi2200.inf` больше не ссылается на отсутствующий `CatalogFile`;
  линтер разрешает отсутствие каталога подписи, но требует, чтобы при
  указанном `CatalogFile` файл `.cat` реально существовал;
* `install.bat`, `uninstall.bat`, `collect-logs.bat` переписаны без ловушек
  cmd.exe (скобки в `echo` внутри блоков, `pnputil -f -d` для Windows 7,
  read-only носитель, `sc start`, `setupapi.dev.log`); добавлены
  `scripts/bat_lint.py` (4 файла) и `diagnostics.bat`;
* добавлен нативный деинсталлятор `iwi2200-uninstall.exe` и NSIS-скрипт
  `installer/iwi2200.nsi`; установщик собирается при наличии `makensis`,
  иначе сборка печатает предупреждение и продолжается без setup.exe;
* добавлен `iwi2200-rootdev.exe` — создаёт/удаляет root-enumerated тестовое
  устройство `ROOT\IWI2200_TEST\0000` с Hardware ID
  `PCI\VEN_8086&DEV_4220` для проверки загрузки драйвера в VM без железа;
* `build/bootstrap_toolchain.sh` умеет скачать индекс пакетов без curl/wget
  (через python3), не передаёт `--sysroot` утилите `dlltool` и не
  перераспаковывает .toolchain, если он уже готов;
* найден и описан **рабочий официальный драйвер** Intel 9.1.2.10 для
  Windows 7 x86 — см. `docs/OFFICIAL_DRIVER_WIN7.md`. Это не часть проекта
  `iwi2200`, а готовое решение для ноутбука на время разработки.
* **2026-12-16 22:51 — этап 0 подтверждён на реальном ноутбуке.** По
  `setupapi.dev.log`: установщик `iwi2200-setup-0.1.2.exe` выполнил
  `pnputil -a` из `C:\Program Files\iwi2200` (22:47:45), опубликовал
  `oem7.inf` и запустил `iwi2200-bind.exe` (22:48:04). После перезагрузки
  `iwi2200-diag.exe` показал адаптер
  `PCI\VEN_8086&DEV_4220&SUBSYS_27018086&REV_05`, версию драйвера 0.1.2.0,
  `DriverEntry ran: yes`, интерфейс `0x00060014`, `NDIS registered: yes`,
  статус `0x00000000`, службу `RUNNING` и код проблемы 10
  (`CM_PROB_FAILED_START`). Wi-Fi намеренно не работает — это этап 0.

## 2. Сборка

Единственный обязательный контур:

```sh
./build/bootstrap_nsis.sh     # если в системе нет makensis
./build/build_and_test.sh
```

Он собирает юнит-тесты (ASan/UBSan), кросс-компилирует `.sys` под x86 и x64,
собирает вариант с отключённой регистрацией, собирает `iwi2200-diag.exe`,
`iwi2200-bind.exe`, `iwi2200-rootdev.exe`, `iwi2200-uninstall.exe`, сверяет
карту регистров, линтит INF и `.bat`, собирает NSIS setup.exe и упаковывает
`dist/` (tar.gz и zip).

Явные команды кросс-сборки (то, что делает скрипт):

```sh
# импорт-библиотеки
.toolchain/bin/dlltool32 -k -d src/ndis/imports/ntoskrnl.def -l build/imports_x86/libntoskrnl.a
.toolchain/bin/dlltool32 -k -d src/ndis/imports/ndis.def     -l build/imports_x86/libndis.a

# x86
.toolchain/bin/i686-w64-mingw32-gcc -std=c11 -Wall -Wextra -Werror -O2 \
    -fno-builtin -fno-stack-protector -D_WIN32_WINNT=0x0601 \
    -Isrc/ndis -Isrc/common -Isrc/hal \
    -I.toolchain/sysroot/usr/share/mingw-w64/include/ddk \
    -c src/ndis/driver.c -o build/obj_x86/driver.o     # и остальные .c так же

.toolchain/bin/i686-w64-mingw32-gcc -shared -nostdlib -Wl,--subsystem,native \
    -Wl,--entry,_DriverEntry@8 -Wl,--disable-stdcall-fixup \
    -Wl,--no-insert-timestamp -o build/sys_x86/iwi2200.sys build/obj_x86/*.o \
    -Lbuild/imports_x86 -lndis -lntoskrnl
```

Для x64 — те же команды с `x86_64-w64-mingw32-gcc`, `dlltool64`,
`imports/ndis64.def`/`ntoskrnl64.def` и `--entry=DriverEntry`.

Статус последней компиляции:

```text
unit tests   : 91 assertions, 0 failures (ASan + UBSan)
driver x86   : PE32 native, imports ndis.sys + ntoskrnl.exe
driver x64   : PE32+ native, imports ndis.sys + ntoskrnl.exe
registers    : 172 constants verified, 0 mismatch(es)
INF lint     : OK (inf/inf_lint.py --strict)
batch lint   : 4 file(s) OK
installer    : dist/iwi2200-setup-0.1.2.exe (NSIS, x86)
zip          : dist/iwi2200-0.1.2-stage0.zip
```

Импорты x86/x64 (проверено чтением таблицы импорта): `ndis.sys` —
`NdisMRegisterMiniportDriver`, `NdisMDeregisterMiniportDriver`;
`ntoskrnl.exe` — `DbgPrintEx`, `RtlInitUnicodeString`, `ZwOpenKey`,
`ZwSetValueKey`, `ZwClose`.

Публикация: релиз **v0.1.2** (prerelease) с `iwi2200-setup-0.1.2.exe`,
zip-пакетом, `.sys`, `.inf`, `iwi2200-diag.exe`, `iwi2200-bind.exe`,
`iwi2200-rootdev.exe`, `iwi2200-uninstall.exe` и `sha256sums.txt`.

## 3. Принятые решения

1. **Тулчейн: MinGW-w64 + собственный заголовок NDIS 6.20.**
   WDK в Linux не компилируется GCC (`#error Compiler version not supported`),
   а MinGW-DDK заканчивается на NDIS 5.1. Поэтому нужный срез NDIS 6.20
   переписан в `src/ndis/ndis_compat.h`, а корректность проверяется тремя
   способами (static asserts, host-тест, `tools/ndis_abi_check.py` против
   реального WDK 10.0.26100). Значения — в `docs/NDIS_ABI.md`.
2. **Этап 0 не трогает железо.** `MiniportInitializeEx` логирует параметры и
   возвращает `NDIS_STATUS_NOT_SUPPORTED`; MMIO/DMA/прошивки нет. Такой `.sys`
   устанавливается и не может уронить систему, что и требуется на этапе 0.
3. **Карта регистров — из FreeBSD `if_iwireg.h`** (не «по памяти»), дословная
   копия лежит в `docs/reference/iwi/`, происхождение и sha256 — в
   `docs/reference/NOTES.md`. Значения, выведенные из packed-структур,
   пересчитывает `tools/verify_regs.py`.
4. **Логирование — своё кольцо + DbgPrintEx.** Кольцо нужно, чтобы в отчёт
   оператора попала история событий, а не только последняя строка.
5. **Сборка без libc** (`-nostdlib`, `-fno-builtin`), `memset/memcpy/memmove`
   свои (`src/ndis/support.c`), форматтер свой (`src/common/iwi_fmt.c`).
6. **Проверка загрузки без DebugView.** В `DriverEntry` пишется
   `Iwi2200DriverEntryRan=1` в ключ службы, потому что DebugView 5.x не
   запускается на Windows 7 (нужны API-set DLL Windows 8+). Для `DbgPrint`
   годится DebugView 4.81, но основной источник истины — метка и
   `iwi2200-diag.exe`.
7. **Принудительная привязка.** `install.bat` и setup.exe вызывают
   `iwi2200-bind.exe`; `pnputil -i -a` остаётся только резервным путём. Пакет
   не подписан, поэтому Windows может выбрать уже установленный подписанный
   драйвер.
8. **`CatalogFile` не указывается, пока пакет не подписан.** Наличие строки
   без `.cat` приводит к ошибке проверки подписи; линтер это ловит.
9. **Официальный драйвер не заменяет цель проекта.** `NETw2v32` 9.1.2.10
   рекомендуется оператору как временное рабочее решение и не входит в
   репозиторий; собственный NDIS 6.20 драйвер остаётся целью проекта.
10. **Установщик как у GMA 900.** NSIS 3 (Unicode) с MUI2/nsDialogs; setup.exe
    не удаляет старую службу перед установкой (иначе она «marked for
    deletion» до перезагрузки), а останавливает её и обновляет пакет.
    Страница параметров и предупреждения явно говорят, что этап 0 не поднимает
    Wi-Fi и заменяет официальный драйвер.
11. **Root-устройство для VM.** `iwi2200-rootdev.exe` позволяет проверить
    установку и `DriverEntry` без 2200BG. Это не замена тесту на реальной
    PCI-карте: root-enumerated устройство даёт `CM_PROB_FAILED_ADD` (код 31).

## 4. Что известно / ограничения

* В соседней Windows 7 VM (Windows 7 SP1 x86, Test Mode) выполнен smoke-тест
  этапа 0: создано `ROOT\IWI2200_TEST\0000` с Hardware ID
  `PCI\VEN_8086&DEV_4220`; пакет добавлен как `oem14.inf`; `iwi2200-bind.exe`
  привязал его; `iwi2200-diag.exe` показал `DriverEntry ran: yes`,
  `Interface version 0x00060014`, `NDIS registered: yes`,
  `NDIS register status 0x00000000`, `Build stage stage0-skeleton`;
  `sc start iwi2200` переводит службу в `RUNNING`; BSOD нет. Устройство
  получает **код 31 (CM_PROB_FAILED_ADD)** — артефакт root-перечисления;
  на реальном PCI-адаптере получен ожидаемый код 10, но отдельный
  DbgPrint-лог `MiniportInitializeEx` на ноутбуке не снимался.
* В VM нет карты 2200BG (только VirtIO Ethernet), поэтому Wi-Fi там не
  проверить; Wi-Fi и BAR0/EEPROM проверяются только на Acer Aspire 1640.
* Графический установщик `iwi2200-setup-0.1.2.exe` **проверен на реальном
  Acer Aspire 1640**: файлы установлены в `C:\Program Files\iwi2200`, пакет
  `oem7.inf` опубликован, `iwi2200-bind.exe` отработал. Деинсталляция и тихий
  режим `/S` ещё не проверялись; их можно прогнать в Windows 7 VM.
* На реальном Acer Aspire 1640 (Windows 7 SP1 x86, CPU Pentium M 1.73 ГГц,
  BIOS Acer 3A05 от 03.09.2005) карта определилась как
  `PCI\VEN_8086&DEV_4220&SUBSYS_27018086&REV_05` на `PCI-шина 6,
  устройство 4, функция 0`. Драйвер 0.1.2.0 загрузился, служба `iwi2200`
  `RUNNING`, устройство — код 10; BSOD после установки `iwi2200` не было.
  В `bugchecks.txt` есть 4 записи `0x8E` (12:56, 17:18, 20:34, 21:22) и
  2 записи `0x7E` от 15.12; они датированы **до** установки `iwi2200`
  (22:47), а сигнатура `0x8E (0xC0000005, 0x00000002, ...)` совпадает с
  известным BSOD GMA 900 preview.40, поэтому к `iwi2200` не относятся.
* Официальный Intel 9.1.2.10 (`NETw2v32.sys`, `NETw2.inf`,
  `NETw2v32.CAT`) из Microsoft Update Catalog подходит Aspire 1640
  (`8086:4220:8086:2701`) и является рабочим вариантом для Windows 7 x86;
  инструкция — `docs/OFFICIAL_DRIVER_WIN7.md`.
* `iwi2200` этапа 0 не поднимает Wi-Fi и при установке заменяет драйвер на
  адаптере. Код 10 в Диспетчере устройств — ожидаемый результат на реальной
  карте.
* Подпись: `osslsigncode` в песочнице нет, `dist/` собирается неподписанным;
  на тестовой машине нужен `testsigning on` или F8. Для x86 Windows 7
  необязательно требовать подпись, но режим `TESTSIGNING` включён скриптом и
  установщиком.
* На x64 Windows без тестовой подписи драйвер не загрузится; x64 пока только
  проверяется кросс-компиляцией. Setup.exe намеренно отказывается работать на
  64-битной Windows.

## 5. Следующий конкретный шаг

Этап 0 подтверждён на реальной карте. Начинать **этап 1**:

1. `NdisMGetDeviceProperty()` → `TranslatedResources` → `NdisMMapIoSpace(BAR0)`;
2. программный сброс (`IWI_CSR_RST`) и проверка `IWI_CSR_INTR`;
3. чтение MAC из EEPROM (`IWI_MEM_EEPROM_CTL`, `IWI_EEPROM_MAC`) и вывод его в
   `DbgView` строкой `[IWI2200] MAC = ...`;
4. корректный `NdisMUnmapIoSpace` в `MiniportHaltEx` (проверка на утечки).

Дополнительно к этапу 1: дублировать MAC в ключ службы (например,
`Iwi2200Mac`) и показывать его в `iwi2200-diag.exe`, потому что DebugView 5.x
на Windows 7 не работает. После сборки этапа 1 прогнать setup.exe на Acer
1640 и прислать новые логи. Проверку деинсталлятора/`/S` можно совместить с
этой установкой в Windows 7 VM. Для работающего Wi-Fi у оператора
по-прежнему остаётся официальный Intel 9.1.2.10 (`NETw2v32`) по
`docs/OFFICIAL_DRIVER_WIN7.md`.
