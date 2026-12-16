# NDIS 6.20 ABI notes

The driver is cross built with MinGW-w64 on Linux. Two problems come from
that:

1. MinGW's DDK stops at NDIS 5.1 — `ddk/ndis.h` has
   `NDIS_MINIPORT_CHARACTERISTICS`, not the NDIS 6
   `NDIS_MINIPORT_DRIVER_CHARACTERISTICS` that a Windows 7 miniport must pass
   to `NdisMRegisterMiniportDriver()`.
2. The real WDK headers cannot be compiled by GCC: `ntddk.h` and `wdm.h`
   contain `#error Compiler version not supported by Windows DDK` for any
   non-MSVC compiler, and the rest of the tree assumes MSVC intrinsics.

`src/ndis/ndis_compat.h` therefore restates the subset of NDIS 6.20 the
driver uses. This document records exactly what was transcribed and how it
was checked, so a later session does not have to trust memory.

## Baseline

* **WDK 10.0.26100.0**, public NuGet packages
  `Microsoft.Windows.WDK.x64` (km headers) and `Microsoft.Windows.SDK.CPP`
  (shared/NDIS headers).
* Files used:
  * `km/ndis.h` — callback typedefs, `NDIS_MINIPORT_DRIVER_CHARACTERISTICS`,
    `NDIS_MINIPORT_INIT_PARAMETERS`, enums, entry point prototypes;
  * `shared/ntddndis.h` — `NDIS_OBJECT_TYPE_*` values;
  * `shared/ndis/types.h`, `shared/ndis/status.h`, `shared/ndis/objectheader.h`;
  * `shared/ifdef.h` — `NET_LUID`.
* Microsoft Learn DDI pages were used as a second source for the structure
  member descriptions (`NDIS_MINIPORT_DRIVER_CHARACTERISTICS`,
  `NDIS_MINIPORT_INIT_PARAMETERS`, `NdisMRegisterMiniportDriver`).

The WDK headers themselves are **not** part of this repository: their licence
does not allow redistribution. Only the resulting constants and the
independently written header are committed.

## Values that the ABI depends on

| Item | Value | Source |
| --- | --- | --- |
| `NDIS_OBJECT_TYPE_MINIPORT_DRIVER_CHARACTERISTICS` | `0x8A` | `shared/ntddndis.h` |
| `NDIS_OBJECT_TYPE_MINIPORT_INIT_PARAMETERS` | `0x81` | same |
| `NDIS_OBJECT_TYPE_MINIPORT_INTERRUPT` | `0x84` | same |
| `NDIS_OBJECT_TYPE_MINIPORT_ADAPTER_NATIVE_802_11_ATTRIBUTES` | `0xA1` | same |
| `NDIS_MINIPORT_DRIVER_CHARACTERISTICS_REVISION_2` | `2` (used for NDIS 6.20) | `km/ndis.h` |
| `NDIS_MINIPORT_INIT_PARAMETERS_REVISION_1` | `1` | same |
| `sizeof(NDIS_MINIPORT_DRIVER_CHARACTERISTICS)` rev 2, x86 / x64 | `0x50` / `0x98` | layout of 23 fields |
| `sizeof(NDIS_MINIPORT_INIT_PARAMETERS)`, x86 / x64 | `0x28` / `0x40` | layout of 9 fields |
| `offsetof(..., DirectOidRequestHandler)` x86 / x64 | `0x48` / `0x88` | layout |
| `NDIS_STATUS` | 32-bit signed `int` | `shared/ndis/types.h` |
| `NDIS_STATUS_SUCCESS` | `0` | `shared/ndis/status.h` → `STATUS_SUCCESS` |
| `NDIS_STATUS_BAD_CHARACTERISTICS` | `0xC0010005` | same |

Revisions matter: revision 2 is the NDIS 6.1+ layout (it adds
`DirectOidRequestHandler` and `CancelDirectOidRequestHandler`), revision 3 adds
`SynchronousOidRequestHandler` only in NDIS 6.80. Windows 7's NDIS 6.20
accepts revision 2, which is what `src/ndis/driver.c` sets.

## Stage 1 mapping APIs

Stage 1 adds the following real NDIS exports to the import library:

| Import (x86 decoration) | DLL | Notes |
| --- | --- | --- |
| `NdisMGetDeviceProperty@24` | `ndis.sys` | six pointers; `AllocatedResourcesTranslated` must be `NULL` before the call |
| `NdisMMapIoSpace@20` | `ndis.sys` | four arguments, but `NDIS_PHYSICAL_ADDRESS` occupies 8 stack bytes |
| `NdisMUnmapIoSpace@12` | `ndis.sys` | three pointer/ULONG arguments |
| `KeStallExecutionProcessor@4` | `hal.dll` | NOT an `ntoskrnl.exe` export (the GMA 900 load test hit error 127 for this) |

`NdisMMapIoSpace@16` (assuming a 4-byte physical address) fails at link time
on x86; the correct stdcall decoration is `@20`.

## How it is checked

Three independent mechanisms:

1. **Static assertions in the header** lock the sizes and the offsets of the
   first and last callback for both architectures. They run on every build,
   including the MinGW x86/x64 cross builds where the real target ABI is used.
2. **`tests/test_abi.c`** runs on the build host (x86_64 Linux) with
   `IWI_ABI_HOST_TEST` and checks the object type ids, status codes, the
   `NET_LUID` bit layout and the x64 offsets at run time under ASan/UBSan.
3. **`tools/ndis_abi_check.py`** compares the transcription against a real
   WDK tree — the check to re-run whenever the WDK baseline changes:

   ```sh
   unzip -q Microsoft.Windows.WDK.x64.*.nupkg -d /tmp/wdk
   unzip -q Microsoft.Windows.SDK.CPP.*.nupkg  -d /tmp/sdk
   python3 tools/ndis_abi_check.py \
       --km     /tmp/wdk/c/Include/10.0.26100.0/km \
       --shared /tmp/sdk/c/Include/10.0.26100.0/shared
   ```

   Current result:

   ```text
   NDIS_MINIPORT_DRIVER_CHARACTERISTICS: 23 fields, WDK prefix matches (23 compared)
   NDIS_MINIPORT_INIT_PARAMETERS: 9 fields, WDK prefix matches (9 compared)
   OK: 5 object types and 2 structures match
   ```

The script is intentionally not part of `build/build_and_test.sh`: the normal
verification loop must work fully offline.

## What is still unverified

* The **calling convention** (`__stdcall`/`NTAPI`) of `DriverEntry`,
  `NdisMRegisterMiniportDriver` and `MiniportInitializeEx` was exercised by the
  Stage 0 hardware test (the adapter reached Code 10 and the driver logged its
  init parameters). The remaining callbacks are not reached while the adapter
  stays down.
* Transcribed structures that are only touched through pointers in Stage 1
  (`NDIS_OID_REQUEST`, `NDIS_MINIPORT_PAUSE_PARAMETERS`,
  `NDIS_MINIPORT_RESTART_PARAMETERS`) are forward declared on purpose; they
  will be transcribed when their handlers are implemented.
* The Stage 0 hardware test on the Acer Aspire 1640 confirmed that Windows 7
  NDIS 6.20 accepts revision 2 and that the marker after
  `NdisMRegisterMiniportDriver` reads success. The Stage 1 imports above have
  been checked by cross-building but still need their first load on Windows 7.
