# iwi2200_diag — Intel PRO/Wireless 2200BG diagnostics

`tools/iwi2200_diag.c` is a small, **read-only** Win32 console utility for the
Intel PRO/Wireless 2200BG (`PCI\VEN_8086&DEV_4220`). It is meant to be copied
to the test machine (Acer Aspire 1640, Windows 7 x86) and run from `cmd.exe`.
The report is plain ASCII/UTF-8 text and can be pasted into a chat or a bug log.

The tool never installs, enables, disables, starts or stops drivers/devices.
It only reads SetupAPI, Service Control Manager, the registry and file
metadata.

## Build

The project toolchain is used (`./.toolchain/bin` after
`build/bootstrap_toolchain.sh`); on a normal Ubuntu box the system
`i686-w64-mingw32-gcc` works just as well. Artifacts go to `/tmp`.

```sh
CC32=./.toolchain/bin/i686-w64-mingw32-gcc
$CC32 -std=c11 -Wall -Wextra -Werror -O2 -D_WIN32_WINNT=0x0601 \
    -c tools/iwi2200_diag.c -o /tmp/diag32.o
$CC32 -o /tmp/iwi2200-diag.exe /tmp/diag32.o \
    -lsetupapi -ladvapi32 -luser32 -lversion

CC64=./.toolchain/bin/x86_64-w64-mingw32-gcc
$CC64 -std=c11 -Wall -Wextra -Werror -O2 -D_WIN32_WINNT=0x0601 \
    -c tools/iwi2200_diag.c -o /tmp/diag64.o
$CC64 -o /tmp/iwi2200-diag64.exe /tmp/diag64.o \
    -lsetupapi -ladvapi32 -luser32 -lversion
```

Both compilations must pass with `-Werror`. `tools/iwi2200_diag.c` is the only
source file; there is no third-party dependency.

## Usage

```text
iwi2200-diag.exe [-v] [-o <file>]
```

| Option | Meaning |
| --- | --- |
| `-v`, `--verbose` | List every present network device, dump **all** SetupAPI properties of each matching 2200BG node, and dump the driver registry key values. |
| `-o <file>` | Duplicate the report into `<file>` (UTF-8, CRLF). `-o<file>` and `-o=<file>` are also accepted. |
| `-h`, `--help`, `-?`, `/?` | Show help and exit with code 0. |

Default output is the short report; `-v` adds the full detail.

## What is printed

1. **Present adapter discovery** — `SetupDiGetClassDevs(GUID_DEVCLASS_NET,
   DIGCF_PRESENT)`. Every network device whose `HardwareID` contains
   `VEN_8086&DEV_4220` is printed with:
   description, instance ID, matching hardware ID, present flag, problem code
   and name (`DEVPKEY_Device_ProblemCode`), config flags (`SPDRP_CONFIGFLAGS`),
   driver version (`DEVPKEY_Device_DriverVersion`, with driver-key registry
   fallback), driver date (`DEVPKEY_Device_DriverDate`), service name
   (`SPDRP_SERVICE`), driver key, INF path/section, manufacturer, location.
2. **Non-present fallback** — if nothing is present, the tool scans all device
   nodes with `DIGCF_ALLCLASSES` (without `DIGCF_PRESENT`) and reports whether
   a 2200BG node exists in a disabled / removed / not-installed state, with an
   explanation. If no node exists anywhere, it says so explicitly.
3. **Driver service `iwi2200`** — `OpenSCManager` / `OpenService` /
   `QueryServiceStatusEx`: state, win32 exit code, PID, display name, type,
   start type, error control and the `.sys` path from `QueryServiceConfig`,
   plus the service description.
4. **Driver file** — existence, size, last-write time (local + UTC), file
   version and version-resource date, company and description of
   `%SystemRoot%\System32\drivers\iwi2200.sys` (and of the resolved service
   image path if it differs). On WOW64 the `Sysnative` path is tried so a
   32-bit build sees the real `System32`.
5. **NDIS version** — `HKLM\SYSTEM\CurrentControlSet\Services\NDIS\Parameters`
   value `NdisVersion` (decoded to `major.minor`). If it is absent or
   unreadable the tool prints `n/a` and does not fail; it also prints the
   `ndis.sys` file version as a fallback.
6. **Summary** — counts, service/file/NDIS status, issue and warning lists,
   `RESULT` and `EXIT CODE`.

## Exit codes

| Code | Meaning |
| --- | --- |
| `0` | A present 2200BG was found and no problems were detected. |
| `1` | The adapter was found, but a problem was detected: not present, non-zero device problem code, service not running/disabled, or the driver file is missing. |
| `2` | No device node with `VEN_8086&DEV_4220` exists on this system. |
| `3` | Usage/internal error (bad arguments, cannot create the log file, SetupAPI enumeration failed). |

## Implementation notes

* Only Win32 APIs and the C11 runtime are used (no external libraries).
* All report strings are ASCII literals or UTF-8 produced with
  `WideCharToMultiByte(CP_UTF8)`; `printf("%ls")`, locale-dependent case
  mapping and `FormatMessage` are not used, so the output is stable across
  system locales.
* Device problem codes are read with `DEVPKEY_Device_ProblemCode` from
  `SetupDiGetDevicePropertyW()`. `CM_Get_DevNode_Status()` lives in
  `cfgmgr32.lib`, which is not part of the required link line; the SetupAPI
  property is its supported equivalent on Windows 7+.
* Console output uses UTF-8 (`SetConsoleOutputCP(CP_UTF8)`); `-o` writes a
  CRLF UTF-8 file so it opens correctly in Windows 7 Notepad.
* No write operations are performed on the system: only `CreateFileW` for the
  user-requested log file is used.

## Quick manual example

```text
C:\> iwi2200-diag.exe -o C:\Users\Public\iwi2200-diag.txt
...
    NDIS version      : 6.30
    RESULT            : OK
    EXIT CODE         : 0

iwi2200_diag: result=OK exit=0
```
