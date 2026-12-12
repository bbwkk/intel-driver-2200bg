# HANDOFF — состояние проекта для следующей сессии/модели

> Обновлено: 2026-12-13. Перед работой прочитать `AGENTS.md` (ТЗ) и этот файл,
> затем `git status` и `git log -n 5`.

## 1. Текущий этап

**Этап 0 — аудит тулчейна и скелет драйвера. Реализован, проверка на железе не
выполнена (ждёт оператора).**

Сделано в рамках этапа:

* структура репозитория по §6 ТЗ (`src/{common,ndis,hal,fw}`, `inf/`, `build/`,
  `docs/`, `tests/`, `tools/`, `scripts/windows/`);
* воспроизводимый тулчейн без root (`build/bootstrap_toolchain.sh`);
* NDIS 6.20 каркас: `DriverEntry`, `MiniportInitializeEx`, `MiniportHaltEx` и
  все обязательные коллбеки, регистрация через
  `NdisMRegisterMiniportDriver()`;
* собственный слой совместимости NDIS 6.20 (`src/ndis/ndis_compat.h`), сверенный
  с реальными заголовками WDK (см. `docs/NDIS_ABI.md`);
* логирование `[IWI2200]` через `DbgPrintEx(DPFLTR_IHVNETWORK_ID, ...)` + кольцо
  последних 32 строк (для дампа при halt/зависании);
* карта регистров 2200BG по iwi(4) (`src/hal/iwi_regs.h`), 172 константы
  машинно сверены с `docs/reference/iwi/if_iwireg.h`;
* INF для NDIS 6.20 + линтер, упаковка `dist/`, диагностическая утилита.

## 2. Сборка

Единственный обязательный контур:

```sh
./build/build_and_test.sh
```

Он собирает юнит-тесты (ASan/UBSan), кросс-компилирует `.sys` под x86 и x64,
собирает вариант с отключённой регистрацией, сверяет карту регистров, линтит INF
и упаковывает `dist/`.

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
```

Публикация: релиз **v0.1.0** (prerelease) с zip-пакетом, `.sys`, `.inf`,
`iwi2200-diag.exe` и `sha256sums.txt`. README и описания релизов — двуязычные
(английский основной, русский вторым), документация в `docs/` — на русском. Релиз:
https://github.com/bbwkk/intel-driver-2200bg/releases/tag/v0.1.0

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

## 4. Что известно / ограничения

* На реальном Acer Aspire 1640 драйвер **ещё не устанавливался** — это
  следующий шаг, см. `docs/TEST_CHECKLIST.md`.
* В Диспетчере устройств ожидается **Код 10** («устройство не может быть
  запущено»): это нормально для этапа 0, потому что HAL ещё нет.
* ABI NDIS не подтверждён загрузкой на Windows: если
  `NdisMRegisterMiniportDriver()` вернёт `NDIS_STATUS_BAD_CHARACTERISTICS`,
  строка будет в `DbgView` — тогда сверять `docs/NDIS_ABI.md`.
* Прошивка не загружается (этап 2), прерывания не регистрируются.
* Подпись: `osslsigncode` в песочнице нет, `dist/` собирается неподписанным;
  на тестовой машине нужен `testsigning on` или F8.

## 5. Следующий конкретный шаг

Этап 1 (после подтверждения оператором этапа 0):

1. `NdisMGetDeviceProperty()` → `TranslatedResources` → `NdisMMapIoSpace(BAR0)`;
2. программный сброс (`IWI_CSR_RST`) и проверка `IWI_CSR_INTR`;
3. чтение MAC из EEPROM (`IWI_MEM_EEPROM_CTL`, `IWI_EEPROM_MAC`) и вывод его в
   `DbgView` строкой `[IWI2200] MAC = ...`;
4. корректный `NdisMUnmapIoSpace` в `MiniportHaltEx` (проверка на утечки).

Не начинать этап 1, пока оператор не пришлёт лог установки этапа 0
(`docs/TEST_CHECKLIST.md`, §4).
