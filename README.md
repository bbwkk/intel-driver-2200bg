<div align="center">
  <img src="docs/assets/logo.svg" width="96" height="96" alt="Intel PRO/Wireless 2200BG">
  <h1>iwi2200</h1>
  <p><em>NDIS 6.20 Native 802.11 driver for Intel PRO/Wireless 2200BG · Windows 7–11 x86/x64</em></p>

  [![License](https://img.shields.io/badge/license-MIT-blue?style=flat-square)](LICENSE)
  [![Platform](https://img.shields.io/badge/platform-Windows%207%E2%80%9311%20x86%2Fx64-0078d4?style=flat-square)](#supported-hardware)
  [![NDIS](https://img.shields.io/badge/NDIS-6.20%20Native%20802.11-2b6cb0?style=flat-square)](#why-a-hand-written-ndis-header)
  [![Stage](https://img.shields.io/badge/stage-1%20of%206-718096?style=flat-square)](#status)
  [![Release](https://img.shields.io/github/v/release/bbwkk/intel-driver-2200bg?include_prereleases&style=flat-square)](https://github.com/bbwkk/intel-driver-2200bg/releases)

  **English** · [Русский](README.ru.md)

  [Features](#features) · [Build](#quick-start) · [Install](#installing-on-the-target-machine) · [Diagnostics](#diagnostics) · [Architecture](#architecture) · [Documentation](#documentation)
</div>

Wi-Fi driver for the **Intel PRO/Wireless 2200BG** (`PCI\VEN_8086&DEV_4220`),
the Centrino-era FullMAC adapter. The upper layer is NDIS 6.20 Native 802.11
(ExtSTA) for Windows 7–11; the lower layer follows the register map of the
open `iwi(4)` driver from OpenBSD/FreeBSD. Development happens on Linux: the
logic and unit tests are built natively with ASan/UBSan, while the kernel
driver is cross compiled with MinGW-w64 for x86 and x64.

> The reference machine for real-hardware testing is an Acer Aspire 1640
> running Windows 7 x86; the project itself is not tied to that laptop.

> [!CAUTION]
> **Need working Wi-Fi right now?** Use the Microsoft-signed Intel 9.1.2.10
> driver (`NETw2v32`) from the Microsoft Update Catalog — instructions and
> hashes are in [docs/OFFICIAL_DRIVER_WIN7.md](docs/OFFICIAL_DRIVER_WIN7.md).
> This repository is still Stage 1, does not bring Wi-Fi up, and its installer
> force-replaces the driver on the adapter (including the working Intel one).

> [!IMPORTANT]
> This is **Stage 1**: the Stage 0 NDIS 6.20 skeleton plus a read-only hardware
> probe. `MiniportInitializeEx` maps BAR0, resets the 2200BG, reads the station
> MAC from the serial EEPROM, logs it as `[IWI2200] [info] MAC = ...`, writes
> it to the service key and unmaps BAR0 again. It still returns
> `NDIS_STATUS_NOT_SUPPORTED` (Device Manager shows "Code 10") and there is no
> DMA, firmware or 802.11 state machine yet, so Wi-Fi still does not work. The
> remaining milestones are tracked in [docs/HANDOFF.md](docs/HANDOFF.md).

## Supported hardware

| PCI ID | Device | Notes |
| --- | --- | --- |
| `PCI\VEN_8086&DEV_4220` | Intel PRO/Wireless 2200BG | the only HwID in the INF, both architectures |
| `PCI\VEN_8086&DEV_4223/4224` | Intel PRO/Wireless 2915ABG | **not supported** on purpose, different chip |
| `PCI\VEN_8086&DEV_1043` | Intel PRO/Wireless 3945ABG | **not supported**, needs an `iwlwifi`-class driver |

The device list lives in [src/hal/iwi_regs.h](src/hal/iwi_regs.h) next to the
chip registers; the INF linter reads it from there, so the `.inf` and the code
cannot drift apart.

## Features

- **NDIS 6.20 skeleton from scratch** — `DriverEntry`, miniport registration
  and every mandatory callback (`InitializeEx`, `HaltEx`, `Pause`, `Restart`,
  OID, send/return, PnP, shutdown) built from Linux without the WDK.
- **Hand-written but verified ABI** — `src/ndis/ndis_compat.h` is checked
  against the WDK 10.0.26100 headers three independent ways:
  `_Static_assert` in the code, an ASan host test, and `tools/ndis_abi_check.py`
  against a real WDK tree. The value table is in [docs/NDIS_ABI.md](docs/NDIS_ABI.md).
- **Register map with sources** — 174 BAR0 constants (CSR, rings, commands,
  EEPROM, descriptors) come from FreeBSD `if_iwireg.h`; 172 of them are
  machine checked on every build by `tools/verify_regs.py`, including packed
  structure sizes and offsets.
- **Logging fit for remote debugging** — `[IWI2200]` prefix,
  `DbgPrintEx(DPFLTR_IHVNETWORK_ID, ...)`, a ring of the last 32 lines and a
  history dump on halt/reset.
- **Proof of load without DebugView** — `DriverEntry` writes
  `Iwi2200DriverEntryRan`, `Iwi2200BuildStage` and the NDIS registration
  status into the service key; `iwi2200-diag.exe` prints them in
  `[3a] Driver entry marker`. Stage 1 adds `Iwi2200Stage1Result`,
  `Iwi2200Bar0Length` and `Iwi2200Mac`, printed in `[3b] Stage 1 hardware
  probe`. This matters because DebugView 5.x does not run on Windows 7 (use
  DebugView 4.81, or rely on the registry marker).
- **Read-only BAR0 reset and EEPROM MAC read** — `src/hal/iwi_hw.c` follows
  `iwi_reset()`/`iwi_read_prom_word()` from `iwi(4)`: stop the bus master,
  initialise the clock, soft-reset the chip, clear the NIC memory window and
  bit-bang the three EEPROM MAC words through the 4 KiB BAR0's indirect
  address/data window (`0x00300040` is *not* a direct BAR0 offset). A mock
  register/EEPROM model checks the sequence under ASan/UBSan
  (`tests/test_iwi_hw.c`).
- **Unsigned install path that actually binds** — `iwi2200-bind.exe` calls
  `UpdateDriverForPlugAndPlayDevicesW(..., INSTALLFLAG_FORCE)` (the same API
  as `devcon update`), so an unsigned package is not outranked by an existing
  signed driver. `scripts/bat_lint.py` guards the `.bat` helpers against the
  cmd.exe parenthesis/redirection traps found in the GMA 900 project.
- **Graphical NSIS installer like the GMA 900 setup** — language selection,
  options page, test-signing switch, force-bound driver, Start Menu shortcuts,
  a Programs and Features entry, a native silent uninstaller and `/S` mode.
  Win32 checks stop the x86 installer on 64-bit Windows before anything is
  changed.
- **No libc in the driver** — its own formatter, `memset/memcpy/memmove`, PE
  native subsystem, `-Wall -Wextra -Werror` on both architectures.
- **Reproducible rootless toolchain** — `build/bootstrap_toolchain.sh`
  unpacks gcc/MinGW from Debian packages into `.toolchain/` when the host has
  no compiler (as in the CI sandbox).
- **INF linter and diagnostics** — package structure, HwID, service and NDIS
  keyword checks; `iwi2200-diag.exe` reports the adapter, service, problem
  code and driver version on the target machine.
- **One-click report like GMA 900** — `iwi2200-report.exe` runs the diagnostic
  tool, collects system/BugCheck/service/setupapi logs and the driver stage
  markers, and packs everything into one `iwi2200-report-*.zip` (no external
  ZIP tool needed; the installer also adds a Start Menu shortcut).

## Status

| Stage | Scope | State |
| --- | --- | --- |
| 0 | Toolchain, NDIS 6.20 skeleton, INF, register map, build/tests | Done; hardware-verified on Acer Aspire 1640 (Windows 7 SP1 x86), 2026-12-16 |
| 1 | PCI BAR0, chip reset, MAC from EEPROM | Implemented; hardware check pending |
| 2 | `ipw2200-bss.fw`, ISR/DPC, RF-kill | Not started |
| 3 | DMA rings, scanning, `OID_DOT11_ENUM_BSS_LIST` | Not started |
| 4 | Association, TX/RX, DHCP | Not started |
| 5 | WPA2-PSK (AES-CCMP), S3/D3, Driver Verifier | Not started |
| 6 | x86_64 audit | Not started |

The detailed checklist, the decisions taken and the next step are in
[docs/HANDOFF.md](docs/HANDOFF.md). The operator instructions for the current
stage are in [docs/TEST_CHECKLIST.md](docs/TEST_CHECKLIST.md).

## Quick start

You need Linux x86_64, `bash`, `python3` and MinGW-w64:

```sh
# Debian / Ubuntu
sudo apt-get install build-essential gcc-mingw-w64-i686 \
                     gcc-mingw-w64-x86-64 python3 nsis

# if there is no compiler and no root (e.g. a CI sandbox)
./build/bootstrap_toolchain.sh
# if makensis is still missing (only NSIS, no compiler re-extraction)
./build/bootstrap_nsis.sh

# the mandatory verification loop
./build/build_and_test.sh
```

The Stage 1 build is published in
[Releases](https://github.com/bbwkk/intel-driver-2200bg/releases/tag/v0.2.1)
(`iwi2200-setup-0.2.1.exe` and `iwi2200-0.2.1-stage1.zip`).

The script runs the tests, cross compiles the driver for x86 and x64, checks
the PE image (subsystem, machine, imports), builds the registration-disabled
variant, cross-checks the register map, lints the INF and packages `dist/`:

```text
dist/
├── iwi2200.sys             NDIS 6.20 miniport, Windows 7 x86
├── iwi2200-x64.sys         x64 build (portability check)
├── iwi2200.inf             installer, PCI\VEN_8086&DEV_4220
├── iwi2200-setup-0.2.1.exe graphical installer (NSIS)
├── iwi2200-diag.exe        diagnostics for the target machine
├── iwi2200-bind.exe        force-binds the INF to the 2200BG adapter
├── iwi2200-uninstall.exe   native uninstaller used by setup.exe
├── iwi2200-report.exe      one-click report: diag + logs, packed into a zip
├── iwi2200-rootdev.exe     root-enumerated test device (VM only)
├── install.bat             script install
├── uninstall.bat           removal
├── collect-logs.bat        BugCheck + DebugView log collection
├── diagnostics.bat         diagnostics with a visible console window
├── iwi2200-ndis620-0.2.1.0.tar.gz
├── iwi2200-0.2.1-stage1.zip
└── README-INSTALL.txt
```

### Verification circuit

| Step | What is checked |
| --- | --- |
| Unit tests | `src/common/` + `src/hal/iwi_hw.c` under ASan/UBSan, 124 assertions |
| ABI test | NDIS structure sizes/offsets, `NET_LUID`, status codes |
| x86 cross build | PE32 native, `-Wall -Wextra -Werror`, `ndis.sys`/`ntoskrnl.exe`/`hal.dll` imports |
| x64 cross build | PE32+ native, same checks |
| Registration-disabled build | `IWI2200_NDIS_REGISTER=0` escape hatch |
| Registers | 172 constants against `docs/reference/iwi/if_iwireg.h` |
| INF | `inf/inf_lint.py --strict` |
| Batch helpers | `scripts/bat_lint.py` (4 files) |
| Installer | NSIS setup.exe + native `iwi2200-uninstall.exe` |
| Packaging | `dist/` + `sha256sums.txt` + archive |

## Installing on the target machine

1. Copy `iwi2200-setup-0.2.1.exe` to the machine with the 2200BG (the reference
   machine is an Acer 1640) and run it. It offers English/Russian UI, enables
   `TESTSIGNING`, stages `iwi2200.inf`, force-binds it with `iwi2200-bind.exe`,
   creates Start Menu shortcuts and registers itself in Programs and Features.
   This package is unsigned and replaces the driver currently bound to the
   adapter — including a working official Intel driver.
2. Answer **Install this driver software anyway** when Windows asks about the
   unsigned driver, then reboot.
3. Run `iwi2200-diag.exe` or the Start Menu shortcut **Diagnostics**:
   `[3a] Driver entry marker` must say `DriverEntry ran: yes`, and
   `[3b] Stage 1 hardware probe` should show `Stage 1 result: ok` plus the
   EEPROM MAC. DebugView is optional (version 4.81 runs on Windows 7; the
   current 5.x release does not).

Silent mode and uninstallation:

```cmd
iwi2200-setup-0.2.1.exe /S
"C:\Program Files\iwi2200\uninstall.exe" /S
```

`/S` suppresses the wizard pages, but Windows can still ask to confirm the
unsigned driver; a failed bind still opens a message box.

The script installer (`install.bat`) performs the same steps; the manual commands are:

```cmd
bcdedit /set testsigning on
pnputil -a iwi2200.inf
iwi2200-bind.exe
```

> [!WARNING]
> The build is not signed (the sandbox has no `osslsigncode`). You may also
> need the F8 "Disable Driver Signature Enforcement" boot entry. Removal is
> the Start Menu entry **Uninstall iwi2200 driver**, `uninstall.exe` or
> `uninstall.bat`; none of them removes the official Intel NETw2v32 package.
> Stage 1 does not bring Wi-Fi up.

## Diagnostics

- `iwi2200-diag.exe` — the `VEN_8086&DEV_4220` adapter, its bound driver and
  version, the device problem code, the `iwi2200` service state and the
  `iwi2200.sys` file; `[3a] Driver entry marker` proves that the kernel loaded
  the image and ran `DriverEntry`, and `[3b] Stage 1 hardware probe` shows the
  reset/EEPROM result, BAR0 length and MAC address.
- `iwi2200-report.exe` — **one click**: runs `iwi2200-diag.exe`, collects the
  same system, BugCheck, service, driver and setupapi data as
  `collect-logs.bat`, and packs it into `iwi2200-report-YYYYMMDD-HHMMSS.zip`
  (next to the tool, or on the Desktop if the tool directory is read-only).
  Send that single zip back. The installer adds a Start Menu shortcut for it.
- `collect-logs.bat` — writes `systeminfo`, `bcdedit`, BugCheck events
  (Event ID 1001), `pnputil`, `driverquery`, the service configuration and the
  diagnostics output into a timestamped folder, plus `sc start iwi2200` and
  `setupapi.dev.log`; with a compatible `dbgview.exe` (4.81) next to it, it
  also captures the `DbgPrint` log. It works from a read-only USB stick.
- Collected logs go to [logs/](logs/README.txt): a regression test is written
  from them before any fix.

> [!NOTE]
> Wi-Fi registers are not reachable from user mode, so the chip state is
> printed by the driver through `DbgPrintEx`, while `iwi2200-diag.exe` reports
> the installation and device state.

## Architecture

```text
                    ┌────────────────────────────────────┐
   Windows 7–11     │  src/ndis/ (NDIS 6.20 miniport)    │
   nwifi.sys ─────► │  driver.c · ndis_compat.h          │
                    │         │  iwi_log / iwi_text      │
                    └─────────┼──────────────────────────┘
                              │ MMIO / delay / log
                    ┌─────────▼──────────────────────────┐
                    │  src/hal/ (2200BG registers)       │
                    │  iwi_regs.h ← if_iwireg.h (iwi(4)) │
                    │  iwi_hw.c  reset + EEPROM bit-bang │
                    └─────────▲──────────────────────────┘
                              │ the same constants
                    ┌─────────┴──────────────────────────┐
                    │  tests/ + tools/verify_regs.py      │
                    │  ASan/UBSan, no hardware            │
                    └────────────────────────────────────┘
```

- **`src/ndis`** — miniport registration and callbacks. The IRQL discipline
  from AGENTS.md: firmware and file I/O at `PASSIVE_LEVEL`, the ISR only
  acknowledges the mask, ring processing happens in the DPC.
- **`src/hal`** — OS-independent hardware logic: the register map plus the
  reset and serial-EEPROM bit-bang sequence (`iwi_hw.c`). The NDIS layer
  supplies the MMIO and delay callbacks, which is what makes the same code
  testable against a mock register file.
- **`src/common`** — what must work both in the kernel and in the tests: the
  formatter, logging with the ring, MAC/hex/status formatting.
- **`src/fw`** — firmware loader, Stage 2 (currently only the plan in
  [src/fw/README.md](src/fw/README.md)).

### Why a hand-written NDIS header

The WDK does not compile with GCC (`#error Compiler version not supported by
Windows DDK`), and the MinGW DDK stops at NDIS 5.1 — no
`NDIS_MINIPORT_DRIVER_CHARACTERISTICS`, no `NdisMRegisterMiniportDriver`.
The required NDIS 6.20 subset is therefore restated in
[src/ndis/ndis_compat.h](src/ndis/ndis_compat.h) and verified against the real
WDK headers; the method and the value table are in
[docs/NDIS_ABI.md](docs/NDIS_ABI.md).

## Repository layout

```text
src/common/    formatter, log ring, status names (C11, no OS)
src/ndis/      DriverEntry, callbacks, ndis_compat.h, import libraries
src/hal/       2200BG register map, reset + EEPROM primitives (iwi_hw.c)
src/fw/        firmware loader (Stage 2)
inf/           iwi2200.inf + inf_lint.py
tests/         native tests (ASan/UBSan) and the framework
tools/         iwi2200_diag.c, iwi2200_bind.c, iwi2200_uninstall.c,
               iwi2200_report.c, zipmini.h, iwi2200_rootdev.c, pe_check.py,
               verify_regs.py, ndis_abi_check.py
installer/     iwi2200.nsi (NSIS graphical installer)
build/         build_and_test.sh, bootstrap_toolchain.sh, bootstrap_nsis.sh
scripts/       bat_lint.py
scripts/windows/ install.bat, uninstall.bat, collect-logs.bat, diagnostics.bat
docs/          HANDOFF.md, TEST_CHECKLIST.md, OFFICIAL_DRIVER_WIN7.md,
               NDIS_ABI.md, reference/
```

## Tests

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

## Documentation

The project documentation in `docs/` is written in Russian; the README and the release notes are bilingual with English as the primary language.

- [docs/HANDOFF.md](docs/HANDOFF.md) — status, decisions, limitations, next step.
- [docs/TEST_CHECKLIST.md](docs/TEST_CHECKLIST.md) — what to verify on the
  Aspire 1640 and which logs to send back.
- [docs/OFFICIAL_DRIVER_WIN7.md](docs/OFFICIAL_DRIVER_WIN7.md) — the working
  Microsoft-signed Intel 9.1.2.10 driver for Windows 7 x86, with hashes and
  installation steps.
- [docs/NDIS_ABI.md](docs/NDIS_ABI.md) — what was checked against the WDK and how.
- [docs/reference/NOTES.md](docs/reference/NOTES.md) — provenance and sha256 of
  the `iwi(4)` reference excerpts.

## Limitations

- Stage 1 only probes the hardware: BAR0 reset and EEPROM MAC read. There is
  no firmware, interrupt, DMA ring or 802.11 state machine yet.
- The Stage 1 hardware path has not been run on a real 2200BG at the time of
  writing; that is the next laptop test. The VM has no 2200BG, and a
  root-enumerated test device fails before `MiniportInitializeEx`.
- OID requests answer `NDIS_STATUS_NOT_SUPPORTED`; `WlanSvc` will not see an adapter.
- The NDIS ABI was confirmed on Windows 7 by the Stage 0 hardware test. The
  new Stage 1 `NdisMMapIoSpace`/`NdisMGetDeviceProperty` imports still need
  their first load test; see [docs/TEST_CHECKLIST.md](docs/TEST_CHECKLIST.md).
- `iwi2200.inf` expects `testsigning`; no signature was produced on Linux, and
  the INF deliberately carries no `CatalogFile` line while unsigned.
- Installing this package replaces an existing working driver (for example the
  official Intel 9.1.2.10 `NETw2v32`) on the adapter.

The project is distributed under the MIT licence — see [LICENSE](LICENSE).
The register map `src/hal/iwi_regs.h` and the reference excerpts in
`docs/reference/iwi/` are BSD-2-Clause, © Damien Bergamini (see
[docs/reference/NOTES.md](docs/reference/NOTES.md)).
