# Справочные исходники iwi(4) — происхождение и проверка

Этот каталог содержит **справочные копии** (reference snapshots) открытого
драйвера Intel PRO/Wireless 2200BG из FreeBSD. Это **не код проекта**:
файлы не собираются, не линкуются в `iwi2200.sys` и не должны
редактироваться. Они нужны как первоисточник числовых значений для
`src/hal/iwi_regs.h` и как материал для машинной сверки
`tools/verify_regs.py`.

## Дата и версия источника

* Скачано: **2026-12-12, 21:19 UTC** (см. mtime файлов).
* Репозиторий: `freebsd/freebsd-src`, ветка **main**.
* Зафиксированный коммит main на момент скачивания:
  **`75e7e3f191666c581f9eddab37cc536564755c0f`**
  (committer date `2026-12-12T19:25:47Z`).
* Скачивание выполнялось `curl -fsSL` с `raw.githubusercontent.com`;
  затем локальные git-blob SHA-1 сверены с GitHub Contents API
  (`/repos/freebsd/freebsd-src/contents/<path>?ref=main`) — совпали
  для всех трёх файлов (см. столбец «git blob»).

## Файлы

| Файл | URL | Размер | Строк | sha256 | git blob (SHA-1) |
|---|---|---|---|---|---|
| `if_iwireg.h` | https://raw.githubusercontent.com/freebsd/freebsd-src/main/sys/dev/iwi/if_iwireg.h | 18660 | 627 | `fb2098e3e157601fe4d7eb757de4f1ad582151c7bd4a4440758d5f730cbb0926` | `b34867677d1285972b8ac2cb1360060c9639a5c9` |
| `if_iwivar.h` | https://raw.githubusercontent.com/freebsd/freebsd-src/main/sys/dev/iwi/if_iwivar.h | 8085 | 262 | `8eeaea6043995f1d4adb6800c6e34ebc123216b14e54d4945b9dde6c35a59c0e` | `ba1e49ef54c0aec3ba9d2c0c37a7e626bcbcd00c` |
| `if_iwi.c` | https://raw.githubusercontent.com/freebsd/freebsd-src/main/sys/dev/iwi/if_iwi.c | 96154 | 3623 | `654efdc98e99dc3f47af4fbf9174319a4d24c655c5436faf91f163af230bc5be` | `8146b513d4e61095bcd80456e890f357a148315f` |

Проверить целостность:

```sh
sha256sum docs/reference/iwi/if_iwireg.h docs/reference/iwi/if_iwivar.h docs/reference/iwi/if_iwi.c
```

Git-blob SHA-1 воспроизводится как `sha1(b"blob <len>\\0" + content)`.

## Лицензия

Все три файла — **BSD-2-Clause** (`SPDX-License-Identifier: BSD-2-Clause`),
Copyright (c) 2004, 2005 **Damien Bergamini** `<damien.bergamini@free.fr>`.
Файлы сохранены дословно, включая оригинальные заголовки лицензии;
никакие copyright-уведомления не удалялись. Драйвер iwi(4) исторически
пришёл из OpenBSD; FreeBSD-версия содержит собственные доработки
(раздельные регистры TX1..TX4, scatter-gather в TX-дескрипторе и т.д.).

`src/hal/iwi_regs.h` является производной работой (набор числовых
констант) и несёт то же уведомление BSD-2-Clause с указанием
первоисточника. При распространении бинарного драйвера условия
BSD-2-Clause требуют сохранения copyright-уведомления и дисклеймера.

## Зачем нужны эти файлы

`src/hal/iwi_regs.h` — самодостаточная карта BAR0 (CSR, прерывания,
команды, кольца, дескрипторы, EEPROM). Каждое числовое значение в нём
помечено комментарием с исходным `#define` из `if_iwireg.h`
(например `/* iwi(4): IWI_CSR_INTR */`), а для вычисляемых величин —
с исходной структурой/строкой `if_iwi.c`.

## Машинная сверка

`tools/verify_regs.py` (python3, только стандартная библиотека):

* парсит `src/hal/iwi_regs.h` и `docs/reference/iwi/if_iwireg.h`;
* для каждого нашего `#define` берёт соответствующий `#define`
  оригинала по таблице `MAPPING` (имена совпадают, но таблица задана
  явно), вычисляет оба выражения и сравнивает числа;
* размеры/смещения (`LAYOUT`) вычисляет из `__packed`-структур
  `if_iwireg.h` (`struct iwi_hdr`, `iwi_frame`, `iwi_cmd_desc`,
  `iwi_tx_desc`) — это ловит арифметические ошибки, а не просто
  сверяет заранее вписанные числа;
* два значения, которых нет в виде `#define` (`IWI_RX_RING_SLOT_STRIDE`,
  `IWI_RING_DMA_ALIGN`), проверяются по явному allowlist со ссылкой на
  строки `if_iwi.c`;
* падает с ненулевым кодом, если значение не совпало, константа не
  найдена в оригинале или для неё нет маппинга. Работает из любого cwd
  (пути считаются от `__file__`).

Запуск и фактический результат на 2026-12-12:

```sh
python3 tools/verify_regs.py
# header:    src/hal/iwi_regs.h
# reference: docs/reference/iwi/if_iwireg.h
# 172 constants verified, 0 mismatch(es)
# 174 constants total: 172 verified against iwi(4) defines/layout + 2 allowlisted from if_iwi.c
# allowlisted: IWI_RING_DMA_ALIGN, IWI_RX_RING_SLOT_STRIDE
```

Проверка «на отказ»: изменение `IWI_CSR_INTR` на `0x0009` и удаление
`IWI_CMD_ASSOCIATE` из копии оригинала дают `1 mismatch(es)` и
`exit=1`.

## Вычисляемые значения и их вывод

Все структуры в `if_iwireg.h` объявлены `__packed`, поэтому смещения —
простая сумма размеров полей (проверено компиляцией отдельного TU,
в репозиторий он не входит).

| Константа | Значение | Вывод |
|---|---|---|
| `IWI_HDR_SIZE` | 4 | `sizeof(struct iwi_hdr)` = 4 × `uint8_t` |
| `IWI_CMD_DESC_SIZE` | 128 | 4 (hdr) + 1 (type) + 1 (len) + 2 (reserved) + 120 (`data`) |
| `IWI_CMD_DESC_DATA_MAX` | 120 | `struct iwi_cmd_desc.data[120]` |
| `IWI_RX_FRAME_HDR_SIZE` | 24 | `sizeof(struct iwi_frame)` |
| `IWI_RX_FRAME_OFF_LEN` | 22 | `offsetof(struct iwi_frame, len)` |
| `IWI_TX_DESC_SIZE` | 128 | 4+4+1+3+1+1+2+1+1+1+1+16+1+1+10+32+4+4+4+24+12 |
| `IWI_TX_DESC_OFF_*` | 0..116 | `offsetof(struct iwi_tx_desc, …)` для всех полей |

Для `struct iwi_tx_desc` нужны два факта из net80211 (сами файлы в
репозиторий не сохранялись, но проверены по GitHub API):

* `IEEE80211_KEYBUF_128_SIZE` = **16** —
  https://raw.githubusercontent.com/freebsd/freebsd-src/main/sys/net80211/ieee80211_crypto.h
  (строка 44; blob `b7d57d7ca3d72958a3e06c57ad7bb72ed340cad8`);
* `struct ieee80211_qosframe_addr4` = **32** байта (`__packed`,
  2+2+6+6+6+2+6+2) —
  https://raw.githubusercontent.com/freebsd/freebsd-src/main/sys/net80211/ieee80211.h
  (строки 112–121; blob `cfe545b24c267828e41a8de5a156409eef97930a`).

`WME_NUM_AC` (=4) нужен только для `struct iwi_wme_params`, который в
`iwi_regs.h` не используется.

Два значения взяты из кода, а не из `#define`:

* `IWI_RX_RING_SLOT_STRIDE` = 4 —
  `if_iwi.c`: `data->reg = IWI_CSR_RX_BASE + i * 4;` (строка 789);
  запись физического адреса слота — `CSR_WRITE_4(sc, data->reg, data->physaddr)`
  (строки 1249, 3144).
* `IWI_RING_DMA_ALIGN` = 4 —
  `if_iwi.c`: `bus_dma_tag_create(..., 4, 0, ...)` для CMD/TX-колец
  (строки 554, 616). Для буферов данных используется выравнивание 1
  (строка 647) — это не значение `IWI_RING_DMA_ALIGN`.

## Важные оговорки

1. **В RX нет дескриптора с длиной.** Слот RX-кольца — это 32-битный
   регистр BAR0 (`IWI_CSR_RX_BASE + 4*i`), в который драйвер пишет
   физический адрес буфера. Устройство кладёт перед кадром
   `struct iwi_hdr` (4 байта) + `struct iwi_frame` (24 байта), а длина
   полезной нагрузки лежит в `iwi_frame.len` (смещение 22). Поэтому
   helper называется `iwi_rx_frame_len()`, а не `iwi_rx_desc_len()`:
   поля длины в RX-дескрипторе у этого чипа не существует.
2. **FreeBSD ≠ OpenBSD.** OpenBSD-версия (`sys/dev/pci/if_iwireg.h`)
   использует индексированные макросы `IWI_CSR_TX_BASE(ac)` и другой
   TX-дескриптор (без `nseg`/`seg_addr`/`seg_len`), а также иные имена
   (`IWI_RST_SW_RESET` вместо `IWI_RST_SOFT_RESET`). Этот проект
   ориентируется на FreeBSD; не смешивайте значения из двух деревьев.
3. `if_iwireg.h` не компилируется «сам по себе»: ему нужны
   `IEEE80211_KEYBUF_128_SIZE`, `IEEE80211_ADDR_LEN`, `WME_NUM_AC`,
   `struct ieee80211_qosframe_addr4` и `__packed` из net80211. Поэтому
   `IWI_TX_DESC_SIZE`/смещения в `iwi_regs.h` — вычисляемые, а не
   «магические» литералы; при изменении размера keybuf в net80211 они
   сдвинутся, и `verify_regs.py` это поймает (вычисление идёт от
   структур оригинала и зафиксированного keybuf=16).
4. Числа действительны для коммита `75e7e3f…`; при повторном
   скачивании обновите sha256/git blob в этой таблице.
5. Проверка C++: в песочнице нет C++ frontend (`cc1plus`/`g++`),
   поэтому C++ TU не собирался. Заголовок написан C++-совместимо:
   только `<stdint.h>`, `static inline`, обёртка `extern "C"`.
   Компиляция C11 проверена `gcc-12` и `x86_64-w64-mingw32-gcc-12-win32`
   с `-Wall -Wextra -Werror`.

## Файлы, созданные в рамках этой задачи

* `docs/reference/iwi/if_iwireg.h`, `if_iwivar.h`, `if_iwi.c` — копии (не изменять);
* `docs/reference/NOTES.md` — этот файл;
* `src/hal/iwi_regs.h` — карта регистров проекта;
* `tools/verify_regs.py` — сверка.
