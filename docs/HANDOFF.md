# HANDOFF — состояние проекта для следующей сессии/модели

> Обновлено: 2026-12-16. Перед работой прочитать `AGENTS.md` (ТЗ) и этот файл,
> затем `git status` и `git log -n 5`.

## 1. Текущий этап

**Этап 1 (PCI BAR0, сброс чипа, MAC из EEPROM) реализован. Первый тест на
реальном Acer Aspire 1640 (Windows 7 SP1 x86) 2026-12-16 выявил ошибку
`bar-too-small`; она исправлена в 0.2.1, но 0.2.1 на железе ещё не проверена.
Этап 0 подтверждён на том же ноутбуке.**

Сделано в рамках этапа 0 ранее:

* структура репозитория по §6 ТЗ, NDIS 6.20 каркас `DriverEntry`/минипорт и
  все обязательные коллбеки;
* собственный слой NDIS 6.20 (`src/ndis/ndis_compat.h`), сверенный с WDK;
* логирование `[IWI2200]` через `DbgPrintEx` + кольцо последних 32 строк;
* карта регистров 2200BG по `iwi(4)` (`src/hal/iwi_regs.h`), 172 константы
  машинно сверены с `docs/reference/iwi/if_iwireg.h`;
* INF, линтеры, `iwi2200-diag.exe`, `iwi2200-bind.exe`, rootless-тулчейн,
  NSIS-установщик и нативный деинсталлятор.

Этап 1 в этой сессии:

* добавлен `src/hal/iwi_hw.c` / `iwi_hw.h`: последовательности
  `iwi_stop_master`/`iwi_reset` и `iwi_read_prom_word` из `if_iwi.c`,
  вынесенные из NDIS и тестируемые на мок-регистрах;
* `MiniportInitializeEx` теперь вызывает `NdisMGetDeviceProperty()`, находит
  translated BAR0, маппит его `NdisMMapIoSpace()`, сбрасывает чип, читает MAC
  из EEPROM, пишет его в лог и в ключ службы и освобождает BAR0
  `NdisMUnmapIoSpace()`. После этого функция по-прежнему возвращает
  `NDIS_STATUS_NOT_SUPPORTED`;
* в лог добавлена строка `[IWI2200] [info] MAC = xx:xx:xx:xx:xx:xx`;
* в ключ службы добавлены `Iwi2200Stage1Result` (строка: `ok`,
  `no-resources`, `no-memory-bar`, `bar-too-small`, `map-failed`,
  `reset-clock-timeout`, `reset-failed`, `mac-read-failed`, `bad-mac`),
  `Iwi2200Bar0Length` и `Iwi2200Mac`;
* `Iwi2200BuildStage` теперь `stage1-eeprom` (на входе `stage1-entry`);
* `iwi2200-diag.exe` выводит новый блок `[3b] Stage 1 hardware probe`;
* добавлен `iwi2200-report.exe` по образцу `gma900-report.exe`: запускает
  `iwi2200-diag.exe`, собирает системные/BugCheck/служба/setupapi логи и
  упаковывает всё в один `iwi2200-report-*.zip`. ZIP пишется своим
  `tools/zipmini.h`; если папка инструмента недоступна для записи, отчёт
  сохраняется на Рабочем столе или в `%TEMP%`;
* установщик `iwi2200-setup-0.2.1.exe` включает `iwi2200-report.exe` и ярлык
  «Собрать отчёт»; версия драйвера/INF — `0.2.1.0`;
* добавлены импорт-библиотеки `hal.def`/`hal64.def`:
  `KeStallExecutionProcessor` берётся из `hal.dll` (как выяснилось в GMA 900);
* юнит-тесты HAL: 5 новых кейсов, всего 124 проверки.
* **Исправление после реального теста 0.2.0:** BAR0 2200BG — это 4 КиБ
  (`0x1000`), а EEPROM-регистры `0x00300040` доступны только через косвенное
  окно `IWI_CSR_INDIRECT_ADDR`/`IWI_CSR_INDIRECT_DATA`. Версия 0.2.0
  ошибочно проверяла `Length >= 0x00300044` и обращалась к `0x00300040` как
  к прямому offset, поэтому на Acer получила `bar-too-small`. В 0.2.1
  минимум BAR0 — `0x1000`, а `iwi_hw.c` использует indirect-окно; мок-тест
  теперь тоже моделирует только indirect-доступ.

## 2. Сборка

Единственный обязательный контур:

```sh
./build/bootstrap_nsis.sh     # если в системе нет makensis
./build/build_and_test.sh
```

Он собирает юнит-тесты (ASan/UBSan), кросс-компилирует `.sys` под x86 и x64,
собирает вариант с отключённой регистрацией, собирает `iwi2200-diag.exe`,
`iwi2200-bind.exe`, `iwi2200-rootdev.exe`, `iwi2200-uninstall.exe`,
`iwi2200-report.exe`, сверяет карту регистров, линтит INF и `.bat`, собирает
NSIS setup.exe и упаковывает `dist/` (tar.gz и zip).

Явные команды кросс-сборки (то, что делает скрипт):

```sh
# импорт-библиотеки
.toolchain/bin/dlltool32 -k -d src/ndis/imports/ntoskrnl.def -l build/imports_x86/libntoskrnl.a
.toolchain/bin/dlltool32 -k -d src/ndis/imports/ndis.def     -l build/imports_x86/libndis.a
.toolchain/bin/dlltool32 -k -d src/ndis/imports/hal.def      -l build/imports_x86/libhal.a

# x86
.toolchain/bin/i686-w64-mingw32-gcc -std=c11 -Wall -Wextra -Werror -O2 \
    -fno-builtin -fno-stack-protector -D_WIN32_WINNT=0x0601 \
    -Isrc/ndis -Isrc/common -Isrc/hal \
    -I.toolchain/sysroot/usr/share/mingw-w64/include/ddk \
    -c src/ndis/driver.c -o build/obj_x86/driver.o     # и остальные .c так же

.toolchain/bin/i686-w64-mingw32-gcc -shared -nostdlib -Wl,--subsystem,native \
    -Wl,--entry,_DriverEntry@8 -Wl,--disable-stdcall-fixup \
    -Wl,--no-insert-timestamp -o build/sys_x86/iwi2200.sys build/obj_x86/*.o \
    -Lbuild/imports_x86 -lndis -lntoskrnl -lhal
```

Для x64 — те же команды с `x86_64-w64-mingw32-gcc`, `dlltool64`,
`imports/*64.def` и `--entry=DriverEntry`.

Статус последней компиляции:

```text
unit tests   : 124 assertions, 0 failures (ASan + UBSan)
driver x86   : PE32 native, 26904 bytes,
               imports hal.dll + ndis.sys + ntoskrnl.exe
driver x64   : PE32+ native, 26330 bytes, same module list
registers    : 172 constants verified, 0 mismatch(es)
INF lint     : OK (inf/inf_lint.py --strict)
batch lint   : 4 file(s) OK
installer    : dist/iwi2200-setup-0.2.1.exe (NSIS, x86)
zip          : dist/iwi2200-0.2.1-stage1.zip
```

Импорты x86/x64 (проверено чтением таблицы импорта):
`ndis.sys` — `NdisMRegisterMiniportDriver`,
`NdisMDeregisterMiniportDriver`, `NdisMGetDeviceProperty`, `NdisMMapIoSpace`,
`NdisMUnmapIoSpace`; `hal.dll` — `KeStallExecutionProcessor`;
`ntoskrnl.exe` — `DbgPrintEx`, `RtlInitUnicodeString`, `ZwOpenKey`,
`ZwSetValueKey`, `ZwClose`. У `NdisMMapIoSpace` на x86 декорация `@20`,
потому что `NDIS_PHYSICAL_ADDRESS` передаётся как 8-байтовое значение.

Публикация: релиз **v0.2.1** (prerelease) с `iwi2200-setup-0.2.1.exe`,
`iwi2200-report.exe`, zip-пакетом, `.sys`, `.inf`, `iwi2200-diag.exe`,
`iwi2200-bind.exe`, `iwi2200-rootdev.exe`, `iwi2200-uninstall.exe` и
`sha256sums.txt`.

## 3. Принятые решения

1. **Тулчейн: MinGW-w64 + собственный заголовок NDIS 6.20.**
   WDK в Linux не компилируется GCC (`#error Compiler version not supported`),
   а MinGW-DDK заканчивается на NDIS 5.1. Нужный срез NDIS 6.20 переписан в
   `src/ndis/ndis_compat.h` и проверяется static assert'ами, host-тестом и
   `tools/ndis_abi_check.py`. Значения — в `docs/NDIS_ABI.md`.
2. **Этап 1 только читает железо.** `MiniportInitializeEx` маппит BAR0,
   сбрасывает чип, читает EEPROM и освобождает BAR0; DMA/прошивки/колец ещё
   нет. Возврат `NDIS_STATUS_NOT_SUPPORTED` сохраняет адаптер выключенным,
   поэтому `WlanSvc` не видит недоделанный Native 802.11-адаптер.
3. **HAL без Windows-типов.** `iwi_hw.c` получает три callback'а (MMIO
   read/write и задержка в микросекундах). Это позволяет тестировать
   последовательности сброса/EEPROM на мок-регистрах и не тащить `ntddk.h` в
   переносимую логику.
4. **MAC без DebugView.** `Iwi2200Mac` и `Iwi2200Stage1Result` пишутся в ключ
   службы, а `iwi2200-diag.exe` выводит их в `[3b]`. DebugView 5.x на
   Windows 7 не работает; DebugView 4.81 остаётся дополнительным каналом.
5. **`KeStallExecutionProcessor` — из `hal.dll`**, не из `ntoskrnl.exe`.
   Это учтено после разбора загрузки GMA 900 (иначе код 39/127).
6. **`NdisMMapIoSpace` импортируется с декорацией `@20`** (x86): четыре
   аргумента, но 64-битный физический адрес занимает 8 байт стека.
   Неправильная `@16` даёт ошибку линковки, что и было поймано сборкой.
7. **Отчёт — один zip.** `iwi2200-report.exe` не требует `zip.exe` или
   PowerShell: используется переносимый `tools/zipmini.h` (метод stored,
   CRC32). При недоступной для записи папке установки отчёт уходит на Рабочий
   стол или в `%TEMP%`; ярлык в «Пуск» добавляет установщик.
8. **Официальный драйвер не заменяет цель проекта.** `NETw2v32` 9.1.2.10
   рекомендуется оператору как рабочий вариант и не входит в репозиторий.
9. **`CatalogFile` не указывается, пока пакет не подписан.** Наличие строки
   без `.cat` ломает проверку подписи; линтер это ловит.
10. **EEPROM — только через indirect-окно.** BAR0 2200BG имеет длину 4 КиБ;
    адреса `0x0030xxxx` (включая `IWI_MEM_EEPROM_CTL = 0x00300040`) — это
    пространство памяти чипа, доступное через `IWI_CSR_INDIRECT_ADDR` и
    `IWI_CSR_INDIRECT_DATA`, а не прямой offset BAR0. Это подтверждено
    `iwi(4)` (`MEM_READ_4`/`MEM_WRITE_4`) и первым тестом 0.2.0 на Acer.
    `IWI_HW_MIN_MMIO_SIZE` равен `0x1000`. Мок-тест намеренно не отвечает на
    прямой offset EEPROM, поэтому регрессия в indirect-доступе будет поймана.

## 4. Что известно / ограничения

* **Этап 0 подтверждён на реальном Acer Aspire 1640** (Windows 7 SP1 x86,
  CPU Pentium M 1.73 ГГц, BIOS Acer 3A05 от 03.09.2005) по логам от
  2026-12-16 22:51: адаптер `PCI\VEN_8086&DEV_4220&SUBSYS_27018086&REV_05`,
  установка через `iwi2200-setup-0.1.2.exe` (setupapi: `pnputil -a` из
  `C:\Program Files\iwi2200` в 22:47:45, `iwi2200-bind.exe` в 22:48:04,
  опубликован `oem7.inf`), после перезагрузки `DriverEntry ran: yes`,
  `NDIS registered: yes`, код устройства 10 (`CM_PROB_FAILED_START`).
  В `bugchecks.txt` 4 × `0x8E` (12:56, 17:18, 20:34, 21:22) и 2 × `0x7E` от
  15.12 — все **до** установки `iwi2200`, сигнатура `0x8E` совпадает с
  известным BSOD GMA 900 preview.40, к `iwi2200` не относятся.
* **Этап 1, проверка 0.2.0 на реальном Acer (2026-12-16 23:29):** получен
  `iwi2200-report-20261216-232935.zip`. Драйвер 0.2.0.0 (`oem8.inf`) на
  `PCI\VEN_8086&DEV_4220&SUBSYS_27018086&REV_05` загрузился: `DriverEntry ran:
  yes`, `NDIS registered: yes`, `Build stage stage1-eeprom`, служба
  `RUNNING`, устройство — код 10. Но `[3b]` показал
  **`Stage 1 result: bar-too-small`, `Iwi2200Bar0Length = 0x1000`**. Причина —
  ошибка в 0.2.0 (ожидался BAR0 >= `0x00300044` и использовался прямой
  offset EEPROM); исправлено в 0.2.1 (indirect-окно). **0.2.1 на реальном
  ноутбуке ещё не проверялась.**
* **Windows 7 VM, проверка 0.2.0 (2026-12-16 20:20–20:21):**
  * `iwi2200-setup-0.2.0.exe /S` установил файлы в `C:\Program Files\iwi2200`;
    в свежей VM без карты 2200BG привязка ожидаемо не удалась (MSG_BIND_FAILED),
    служба не создаётся;
  * `iwi2200-report.exe` отработал и создал 13-записный
    `iwi2200-report-20261216-202032.zip` (511 818 байт) с `diag.txt`,
    `systeminfo.txt`, `setupapi.dev.log` и др. — утилита отчёта проверена;
  * через установленный `iwi2200-rootdev.exe` создано
    `ROOT\IWI2200_TEST\0000`, пакет опубликован как `oem13.inf`,
    `iwi2200-bind.exe` привязал его, `sc start iwi2200` — `RUNNING`;
    `iwi2200-diag.exe` показал `DriverEntry ran: yes`, `Build stage
    stage1-eeprom`, код устройства 31 и `[3b] not recorded`. То есть новый
    образ с импортами `NdisMMapIoSpace`/`NdisMGetDeviceProperty`/`hal.dll`
    загружается на Windows 7, но root-устройство не доходит до
    `MiniportInitializeEx`;
  * недостаток VM: карты 2200BG нет, поэтому `Stage 1 result: ok` и MAC можно
    получить только на Acer;
  * `/S` подавляет страницы мастера, но Windows всё равно показывает запрос
    подтверждения неподписанного драйвера, а неудачная привязка открывает
    MessageBox — полностью «безголовым» silent-режим не является.
* Деинсталлятор `iwi2200-setup-0.2.1.exe` на реальной машине ещё не
  проверялся (в VM его тоже стоит прогнать отдельно).
* `iwi2200` этапа 1 **не поднимает Wi-Fi**. При установке он заменяет
  официальный `NETw2v32`; для возврата Wi-Fi нужен официальный Intel 9.1.2.10.
* **Официальный Intel 9.1.2.10 подтверждён на реальном Acer (2026-12-16):**
  оператор установил пакет через локальный NSIS-установщик (файлы из
  Microsoft Update Catalog без изменений) и подключился к Wi-Fi сети. Для
  Windows 7 x86 задача решена официальным драйвером; на Acer снова активен
  `NETw2v32`, а тестовый `iwi2200` заменён. Разработка `iwi2200` теперь имеет
  смысл только как отдельная цель для Windows 8/8.1/10 x86 или как
  open-source эксперимент; она больше не блокирует работу Wi-Fi на Win7.
* **Windows 8/8.1/10 x86:** пользователь хочет проверить официальный пакет
  на новых 32-битных Windows. Статически барьеров не видно: `NETw2.inf`
  выбирает `Device.NT.6.0` на Vista и новее, `NETw2v32.sys` импортирует
  только стандартные NDIS 6.0/NT/HAL функции, явных проверок версии ОС нет;
  Microsoft Update Catalog указывает Windows 8/8.1. Реальный тест ещё не
  проведён — в песочнице есть только Windows 7 VM. Текущий официальный
  установщик не блокирует 32-битные 8/8.1/10. Решено сначала проверить его,
  прежде чем делать производный пакет или clean-room драйвер.
* Подпись: `osslsigncode` в песочнице нет, `dist/` неподписан; на тестовой
  машине нужен `testsigning on` или F8. Setup.exe намеренно отказывается
  работать на 64-битной Windows; x64 пока только кросс-компиляция.

## 5. Следующий конкретный шаг

Для работы Wi-Fi на Windows 7 x86 ничего делать не нужно: официальный
драйвер 9.1.2.10 установлен и подключился к сети.

Для Windows 8/8.1/10 x86 следующий шаг — найти тестовый стенд (отдельный
ПК/ноутбук/VM с 32-битной Windows 8, 8.1 или 10), запустить на нём тот же
`Intel-2200BG-9.1.2.10-win7-x86-setup.exe` и проверить версию драйвера и
подключение к Wi-Fi. Если пакет не встанет или не заработает, сохранить
`setupapi.dev.log`, `pnputil -e`, код устройства и `sc query NETw2v32` и
вернуться к выбору: свой пакет на базе официального бинарника или
clean-room `iwi2200` для 8/8.1/10.

Если продолжаем разработку `iwi2200` (цель — Windows 8/8.1/10 x86):

1. Установить `iwi2200-setup-0.2.1.exe` на Acer Aspire 1640 (Windows 7 x86),
   перезагрузиться, запустить `iwi2200-diag.exe`.
2. Проверить `[3a]`: `Build stage = stage1-eeprom`, `DriverEntry ran: yes`;
   `[3b]`: `Stage 1 result = ok` и реальный MAC (сверить с наклейкой/прежним
   официальным драйвером). Устройство должно показывать код 10.
3. Запустить `iwi2200-report.exe` и прислать `iwi2200-report-*.zip`.
4. Если результата `ok` нет — прислать отчёт; код причины в `Stage 1 result`
   укажет, где остановиться (см. таблицу в `docs/TEST_CHECKLIST.md`).

Только после подтверждения этапа 1 начинать **этап 2** (прошивка
`ipw2200-bss.fw`, ISR/DPC, RF-kill). На этапе 2 понадобятся:

1. загрузка `bootcode → ucode → main` на `PASSIVE_LEVEL`;
2. `NdisMRegisterInterruptEx`/`MiniportInterrupt`/`MiniportInterruptDPC` по
   дисциплине IRQL из `AGENTS.md`;
3. чтение `IWI_CSR_IO`/`IWI_IO_RADIO_ENABLED` и `OID_DOT11_HARDWARE_PHY_STATE`;
4. метка `IWI_INTR_FW_INITED` в логе/ключе службы.
