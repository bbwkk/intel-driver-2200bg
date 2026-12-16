#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# build/build_and_test.sh - the mandatory verification loop of this project.
#
#   1. build and run the native unit tests (ASan + UBSan, 100 % green),
#   2. cross compile iwi2200.sys for x86 (Windows 7 x86, the reference laptop)
#      and for x64, both with -Wall -Wextra -Werror,
#   3. compile the "registration disabled" variant as an ABI escape hatch,
#   4. cross-check src/hal/iwi_regs.h against the vendored iwi(4) sources,
#   5. lint inf/iwi2200.inf and the Windows batch helpers,
#   6. assemble dist/ (driver, INF, diagnostics, helper tools, NSIS setup.exe,
#      sha256, tar.gz and zip).
#
# Everything runs on a plain Ubuntu/Debian x86_64 host without root; when the
# host has no compiler the project-local .toolchain from
# build/bootstrap_toolchain.sh is used instead; build/bootstrap_nsis.sh
# supplies makensis for the graphical installer.
#
# Environment overrides:
#   CC / CROSS_CC_X86 / CROSS_CC_X64   compilers
#   SKIP_TESTS=1                       skip step 1 (never for a commit)
#   NO_STRICT_INF=1                    downgrade INF linter warnings
# ---------------------------------------------------------------------------
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD="${BUILD_DIR:-$ROOT/build}"
DIST="$ROOT/dist"
TOOLCHAIN="$ROOT/.toolchain"
VERSION="0.2.0.0"
PRODUCT_VERSION="${VERSION%.0}"

# Project-local helpers (makensis, ...) win over the system ones.
[ -d "$TOOLCHAIN/bin" ] && PATH="$TOOLCHAIN/bin:$PATH"

STEP_LOG="$BUILD/steps.log"

if [ -t 1 ]; then
    C_INFO=$'\033[1;34m'; C_OK=$'\033[1;32m'; C_ERR=$'\033[1;31m'; C_OFF=$'\033[0m'
else
    C_INFO=''; C_OK=''; C_ERR=''; C_OFF=''
fi

step() {
    printf '%s==> %s%s\n' "$C_INFO" "$*" "$C_OFF"
    printf '%s\n' "$*" >>"$STEP_LOG"
}
info() { printf '    %s\n' "$*"; }
die()  { printf '%sERROR: %s%s\n' "$C_ERR" "$*" "$C_OFF" >&2; exit 1; }

mkdir -p "$BUILD"
: >"$STEP_LOG"

# ---------------------------------------------------------------------------
# Toolchain discovery
# ---------------------------------------------------------------------------
pick() { # pick <env override> <name...>
    local override="$1"; shift
    if [ -n "$override" ]; then printf '%s' "$override"; return 0; fi
    local candidate
    for candidate in "$@"; do
        if command -v "$candidate" >/dev/null 2>&1; then printf '%s' "$candidate"; return 0; fi
    done
    return 1
}

NATIVE_CC="$(pick "${CC:-}" gcc cc clang || true)"
if [ -z "$NATIVE_CC" ] && [ -x "$TOOLCHAIN/bin/gcc" ]; then
    NATIVE_CC="$TOOLCHAIN/bin/gcc"
fi
MINGW32_CC="$(pick "${CROSS_CC_X86:-}" i686-w64-mingw32-gcc || true)"
if [ -z "$MINGW32_CC" ] && [ -x "$TOOLCHAIN/bin/i686-w64-mingw32-gcc" ]; then
    MINGW32_CC="$TOOLCHAIN/bin/i686-w64-mingw32-gcc"
fi
MINGW64_CC="$(pick "${CROSS_CC_X64:-}" x86_64-w64-mingw32-gcc || true)"
if [ -z "$MINGW64_CC" ] && [ -x "$TOOLCHAIN/bin/x86_64-w64-mingw32-gcc" ]; then
    MINGW64_CC="$TOOLCHAIN/bin/x86_64-w64-mingw32-gcc"
fi
DLLTOOL32="$(pick "" i686-w64-mingw32-dlltool || true)"
DLLTOOL64="$(pick "" x86_64-w64-mingw32-dlltool || true)"

if [ -z "$NATIVE_CC" ]; then
    die "no native C compiler (install gcc, or run build/bootstrap_toolchain.sh)"
fi
if [ -z "$MINGW32_CC" ] || [ -z "$MINGW64_CC" ]; then
    die "no MinGW-w64 cross compiler (install gcc-mingw-w64, or run build/bootstrap_toolchain.sh)"
fi
if [ -z "$DLLTOOL32" ] && [ -x "$TOOLCHAIN/bin/dlltool32" ]; then DLLTOOL32="$TOOLCHAIN/bin/dlltool32"; fi
if [ -z "$DLLTOOL64" ] && [ -x "$TOOLCHAIN/bin/dlltool64" ]; then DLLTOOL64="$TOOLCHAIN/bin/dlltool64"; fi
[ -n "$DLLTOOL32" ] || die "i686-w64-mingw32-dlltool not found"
[ -n "$DLLTOOL64" ] || die "x86_64-w64-mingw32-dlltool not found"

if [ -n "${MINGW_DDK_INCLUDE:-}" ]; then
    DDK_INCLUDE="$MINGW_DDK_INCLUDE"
elif [ -d "$TOOLCHAIN/sysroot/usr/share/mingw-w64/include/ddk" ]; then
    DDK_INCLUDE="$TOOLCHAIN/sysroot/usr/share/mingw-w64/include/ddk"
else
    DDK_INCLUDE="$("$MINGW32_CC" -print-sysroot)/usr/share/mingw-w64/include/ddk"
fi
[ -d "$DDK_INCLUDE" ] || die "MinGW DDK headers not found (looked in $DDK_INCLUDE)"

RUNNER=()
SAN_RUNTIME=""
if [ -d "$TOOLCHAIN/sysroot/usr/lib/x86_64-linux-gnu" ]; then
    SAN_RUNTIME="$TOOLCHAIN/sysroot/usr/lib/x86_64-linux-gnu:$TOOLCHAIN/sysroot/lib/x86_64-linux-gnu"
fi

step "toolchain"
info "native : $("$NATIVE_CC" --version | head -n 1)"
info "x86    : $("$MINGW32_CC" --version | head -n 1)"
info "x64    : $("$MINGW64_CC" --version | head -n 1)"
info "ddk    : $DDK_INCLUDE"
info "python : $(python3 --version 2>&1)"
{
    echo "build date      : $(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo "native compiler : $("$NATIVE_CC" --version | head -n 1)"
    echo "x86 compiler    : $("$MINGW32_CC" --version | head -n 1)"
    echo "x64 compiler    : $("$MINGW64_CC" --version | head -n 1)"
    echo "ddk headers     : $DDK_INCLUDE"
    echo "uname           : $(uname -a)"
} >"$BUILD/env_report.txt"

CFLAGS_NATIVE_BASE="-std=c11 -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer"
CFLAGS_NATIVE_SAN="-fsanitize=address,undefined -no-pie"
CFLAGS_KERNEL="-std=c11 -Wall -Wextra -Werror -O2 -fno-builtin -fno-stack-protector -D_WIN32_WINNT=0x0601 -D_IWI2200_KERNEL=1"

# ---------------------------------------------------------------------------
# 1. native unit tests
# ---------------------------------------------------------------------------
if [ "${SKIP_TESTS:-0}" != "1" ]; then
    step "unit tests (ASan + UBSan)"
    TEST_BIN="$BUILD/unit_tests"
    # shellcheck disable=SC2086
    "$NATIVE_CC" $CFLAGS_NATIVE_BASE $CFLAGS_NATIVE_SAN \
        -I"$ROOT/src/common" -I"$ROOT/src/ndis" -I"$ROOT/src/hal" \
        -I"$ROOT/tests" \
        "$ROOT"/src/common/*.c "$ROOT"/src/hal/iwi_hw.c "$ROOT"/tests/*.c \
        -o "$TEST_BIN"

    TEST_LOG="$BUILD/unit_tests.log"
    if [ -n "$SAN_RUNTIME" ]; then
        LD_LIBRARY_PATH="$SAN_RUNTIME${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
            "$TEST_BIN" >"$TEST_LOG" 2>&1 || {
                tail -n 40 "$TEST_LOG" >&2
                die "unit tests failed (full log: $TEST_LOG)"
            }
    else
        "$TEST_BIN" >"$TEST_LOG" 2>&1 || {
            tail -n 40 "$TEST_LOG" >&2
            die "unit tests failed (full log: $TEST_LOG)"
        }
    fi
    grep -q "RESULT: PASS" "$TEST_LOG" || die "unit tests did not report PASS"
    info "$(grep -E '^[0-9]+ assertions' "$TEST_LOG" | tail -n 1)"
else
    step "unit tests skipped (SKIP_TESTS=1)"
fi

# ---------------------------------------------------------------------------
# 2. cross compile the NDIS miniport
# ---------------------------------------------------------------------------
build_driver() { # build_driver <arch> <cc> <dlltool> <entry> <outdir> <register>
    local arch="$1" cc="$2" dlltool="$3" entry="$4" outdir="$5" reg="$6"
    local objdir="$BUILD/obj_$arch"
    local implibdir="$BUILD/imports_$arch"
    local defsuffix="" src=""

    [ "$arch" = "x86" ] || defsuffix="64"

    rm -rf "$objdir" "$implibdir"
    mkdir -p "$objdir" "$implibdir" "$outdir"

    "$dlltool" -k -d "$ROOT/src/ndis/imports/ntoskrnl$defsuffix.def" \
        -l "$implibdir/libntoskrnl.a"
    "$dlltool" -k -d "$ROOT/src/ndis/imports/ndis$defsuffix.def" \
        -l "$implibdir/libndis.a"
    "$dlltool" -k -d "$ROOT/src/ndis/imports/hal$defsuffix.def" \
        -l "$implibdir/libhal.a"

    for src in "$ROOT"/src/ndis/*.c "$ROOT"/src/common/*.c \
               "$ROOT"/src/hal/*.c; do
        # shellcheck disable=SC2086
        "$cc" $CFLAGS_KERNEL -DIWI2200_NDIS_REGISTER="$reg" \
            -I"$ROOT/src/ndis" -I"$ROOT/src/common" -I"$ROOT/src/hal" \
            -I"$DDK_INCLUDE" \
            -c "$src" -o "$objdir/$(basename "${src%.c}").o"
    done

    "$cc" -shared -nostdlib -Wl,--subsystem,native \
        -Wl,--entry,"$entry" -Wl,--disable-stdcall-fixup \
        -Wl,--no-insert-timestamp \
        -o "$outdir/iwi2200.sys" "$objdir"/*.o \
        -L"$implibdir" -lndis -lntoskrnl -lhal

    local expect=(--expect-machine "$arch" --expect-import ntoskrnl.exe)
    if [ "$reg" = "1" ]; then
        expect+=(--expect-import ndis.sys)
        expect+=(--expect-import hal.dll)
    fi
    python3 "$ROOT/tools/pe_check.py" "$outdir/iwi2200.sys" "${expect[@]}"
}

step "cross compile driver (x86, Windows 7)"
build_driver x86 "$MINGW32_CC" "$DLLTOOL32" "_DriverEntry@8" "$BUILD/sys_x86" 1
info "build/sys_x86/iwi2200.sys ($(stat -c '%s' "$BUILD/sys_x86/iwi2200.sys") bytes)"

step "cross compile driver (x64, portability check)"
build_driver x64 "$MINGW64_CC" "$DLLTOOL64" "DriverEntry" "$BUILD/sys_x64" 1
info "build/sys_x64/iwi2200.sys ($(stat -c '%s' "$BUILD/sys_x64/iwi2200.sys") bytes)"

step "cross compile registration-disabled variant (x86, escape hatch)"
build_driver x86 "$MINGW32_CC" "$DLLTOOL32" "_DriverEntry@8" "$BUILD/sys_x86_inert" 0
info "build/sys_x86_inert/iwi2200.sys (no NDIS import, not shipped)"

# ---------------------------------------------------------------------------
# 3. diagnostics tool (user mode, builds only when present)
# ---------------------------------------------------------------------------
if [ -f "$ROOT/tools/iwi2200_diag.c" ]; then
    step "user mode diagnostic tool (iwi2200-diag.exe)"
    mkdir -p "$BUILD/tools"
    # shellcheck disable=SC2086
    "$MINGW32_CC" -std=c11 -Wall -Wextra -Werror -O2 -D_WIN32_WINNT=0x0601 \
        -c "$ROOT/tools/iwi2200_diag.c" -o "$BUILD/tools/iwi2200_diag.o"
    "$MINGW32_CC" -o "$BUILD/tools/iwi2200-diag.exe" \
        "$BUILD/tools/iwi2200_diag.o" \
        -lsetupapi -ladvapi32 -luser32 -lversion
    python3 "$ROOT/tools/pe_check.py" "$BUILD/tools/iwi2200-diag.exe" \
        --expect-machine x86 --expect-subsystem windows-console --user-mode
    info "build/tools/iwi2200-diag.exe ($(stat -c '%s' "$BUILD/tools/iwi2200-diag.exe") bytes)"

    "$MINGW64_CC" -std=c11 -Wall -Wextra -Werror -O2 -D_WIN32_WINNT=0x0601 \
        -c "$ROOT/tools/iwi2200_diag.c" -o "$BUILD/tools/iwi2200_diag64.o"
    "$MINGW64_CC" -o "$BUILD/tools/iwi2200-diag64.exe" \
        "$BUILD/tools/iwi2200_diag64.o" \
        -lsetupapi -ladvapi32 -luser32 -lversion
    python3 "$ROOT/tools/pe_check.py" "$BUILD/tools/iwi2200-diag64.exe" \
        --expect-machine x64 --expect-subsystem windows-console --user-mode
    info "build/tools/iwi2200-diag64.exe ($(stat -c '%s' "$BUILD/tools/iwi2200-diag64.exe") bytes)"
else
    step "diagnostic tool skipped (tools/iwi2200_diag.c absent)"
fi

# ---------------------------------------------------------------------------
# 3b. force-bind helper (newdev API, the same call devcon update makes)
# ---------------------------------------------------------------------------
step "user mode bind helper (iwi2200-bind.exe)"
[ -f "$ROOT/tools/iwi2200_bind.c" ] || die "tools/iwi2200_bind.c is missing"
"$MINGW32_CC" -std=c11 -Wall -Wextra -Werror -O2 -D_WIN32_WINNT=0x0601 \
    -c "$ROOT/tools/iwi2200_bind.c" -o "$BUILD/tools/iwi2200_bind.o"
"$MINGW32_CC" -o "$BUILD/tools/iwi2200-bind.exe" \
    "$BUILD/tools/iwi2200_bind.o" -lnewdev
python3 "$ROOT/tools/pe_check.py" "$BUILD/tools/iwi2200-bind.exe" \
    --expect-machine x86 --expect-subsystem windows-console --user-mode
info "build/tools/iwi2200-bind.exe ($(stat -c '%s' "$BUILD/tools/iwi2200-bind.exe") bytes)"

# ---------------------------------------------------------------------------
# 3c. root-enumerated test device helper (for driver bring-up in a VM)
# ---------------------------------------------------------------------------
step "user mode root device helper (iwi2200-rootdev.exe)"
[ -f "$ROOT/tools/iwi2200_rootdev.c" ] || die "tools/iwi2200_rootdev.c is missing"
"$MINGW32_CC" -std=c11 -Wall -Wextra -Werror -O2 -D_WIN32_WINNT=0x0601 \
    -c "$ROOT/tools/iwi2200_rootdev.c" -o "$BUILD/tools/iwi2200_rootdev.o"
"$MINGW32_CC" -o "$BUILD/tools/iwi2200-rootdev.exe" \
    "$BUILD/tools/iwi2200_rootdev.o" -lsetupapi
python3 "$ROOT/tools/pe_check.py" "$BUILD/tools/iwi2200-rootdev.exe" \
    --expect-machine x86 --expect-subsystem windows-console --user-mode
info "build/tools/iwi2200-rootdev.exe ($(stat -c '%s' "$BUILD/tools/iwi2200-rootdev.exe") bytes)"

# ---------------------------------------------------------------------------
# 3d. native uninstaller used by the NSIS setup
# ---------------------------------------------------------------------------
step "user mode uninstall helper (iwi2200-uninstall.exe)"
[ -f "$ROOT/tools/iwi2200_uninstall.c" ] || die "tools/iwi2200_uninstall.c is missing"
"$MINGW32_CC" -std=c11 -Wall -Wextra -Werror -O2 -D_WIN32_WINNT=0x0601 \
    -c "$ROOT/tools/iwi2200_uninstall.c" -o "$BUILD/tools/iwi2200_uninstall.o"
"$MINGW32_CC" -o "$BUILD/tools/iwi2200-uninstall.exe" \
    "$BUILD/tools/iwi2200_uninstall.o"
python3 "$ROOT/tools/pe_check.py" "$BUILD/tools/iwi2200-uninstall.exe" \
    --expect-machine x86 --expect-subsystem windows-console --user-mode
info "build/tools/iwi2200-uninstall.exe ($(stat -c '%s' "$BUILD/tools/iwi2200-uninstall.exe") bytes)"

# ---------------------------------------------------------------------------
# 3e. one-click report collector (diag + system logs + setupapi, packed in zip)
# ---------------------------------------------------------------------------
step "user mode report collector (iwi2200-report.exe)"
[ -f "$ROOT/tools/iwi2200_report.c" ] || die "tools/iwi2200_report.c is missing"
"$MINGW32_CC" -std=c11 -Wall -Wextra -Werror -O2 -D_WIN32_WINNT=0x0601 \
    -c "$ROOT/tools/iwi2200_report.c" -o "$BUILD/tools/iwi2200_report.o"
"$MINGW32_CC" -o "$BUILD/tools/iwi2200-report.exe" \
    "$BUILD/tools/iwi2200_report.o" -lshell32
python3 "$ROOT/tools/pe_check.py" "$BUILD/tools/iwi2200-report.exe" \
    --expect-machine x86 --expect-subsystem windows-console --user-mode
info "build/tools/iwi2200-report.exe ($(stat -c '%s' "$BUILD/tools/iwi2200-report.exe") bytes)"

# ---------------------------------------------------------------------------
# 4. register map cross-check
# ---------------------------------------------------------------------------
step "register map cross-check against iwi(4)"
python3 "$ROOT/tools/verify_regs.py" || die "register map drifted from iwi(4)"

# ---------------------------------------------------------------------------
# 5. INF lint
# ---------------------------------------------------------------------------
step "INF lint"
LINT_ARGS=(inf/iwi2200.inf)
if [ "${NO_STRICT_INF:-0}" != "1" ]; then LINT_ARGS+=(--strict); fi
if ! python3 "$ROOT/inf/inf_lint.py" "${LINT_ARGS[@]}"; then
    die "INF lint failed"
fi

# ---------------------------------------------------------------------------
# 5b. Windows batch helper lint (cmd.exe parsing traps)
# ---------------------------------------------------------------------------
step "batch helper lint"
python3 "$ROOT/scripts/bat_lint.py" || die "batch helper lint failed"

# ---------------------------------------------------------------------------
# 6. package dist/
# ---------------------------------------------------------------------------
step "package dist/"
rm -rf "$DIST"
mkdir -p "$DIST"
cp "$BUILD/sys_x86/iwi2200.sys" "$DIST/iwi2200.sys"
cp "$BUILD/sys_x64/iwi2200.sys" "$DIST/iwi2200-x64.sys"
cp "$ROOT/inf/iwi2200.inf" "$DIST/iwi2200.inf"
cp "$ROOT"/scripts/windows/*.bat "$DIST/"
if [ -f "$BUILD/tools/iwi2200-diag.exe" ]; then
    cp "$BUILD/tools/iwi2200-diag.exe" "$DIST/iwi2200-diag.exe"
    cp "$BUILD/tools/iwi2200-diag64.exe" "$DIST/iwi2200-diag64.exe"
fi
cp "$BUILD/tools/iwi2200-bind.exe" "$DIST/iwi2200-bind.exe"
cp "$BUILD/tools/iwi2200-rootdev.exe" "$DIST/iwi2200-rootdev.exe"
cp "$BUILD/tools/iwi2200-uninstall.exe" "$DIST/iwi2200-uninstall.exe"
cp "$BUILD/tools/iwi2200-report.exe" "$DIST/iwi2200-report.exe"
chmod 644 "$DIST/iwi2200.inf" "$DIST/"*.bat
chmod 755 "$DIST/iwi2200.sys" "$DIST/iwi2200-x64.sys" \
    "$DIST/iwi2200-bind.exe" "$DIST/iwi2200-rootdev.exe" \
    "$DIST/iwi2200-uninstall.exe" "$DIST/iwi2200-report.exe"

cat >"$DIST/README-INSTALL.txt" <<EOF
iwi2200 NDIS 6.20 Native 802.11 miniport, version $VERSION
Built $(date -u +%Y-%m-%dT%H:%M:%SZ) on $(uname -s)/$(uname -m)

Contents
  iwi2200.sys        x86 build for Windows 7 x86 (Acer Aspire 1640 target)
  iwi2200-x64.sys    x64 build, portability check only - do NOT install it
                     on a 32-bit machine
  iwi2200.inf        NDIS 6.20 installation file (PCI\VEN_8086&DEV_4220)
  iwi2200-setup-$PRODUCT_VERSION.exe  graphical installer (recommended)
  iwi2200-diag.exe   user mode diagnostics, x86 (run this on Windows 7 x86)
  iwi2200-diag64.exe same tool for x64 Windows
  iwi2200-bind.exe   force-binds iwi2200.inf to PCI\VEN_8086&DEV_4220
  iwi2200-uninstall.exe  native uninstaller used by setup.exe
  iwi2200-report.exe one-click report: diag + system logs packed into a zip
  iwi2200-rootdev.exe creates/removes a root-enumerated test device in a VM
  install.bat        script installer: testsigning + pnputil + bind
  uninstall.bat      removes the driver package and the iwi2200 service
  collect-logs.bat   gathers driver state, BugCheck events and DebugView log
  diagnostics.bat    runs iwi2200-diag.exe and keeps the window open

Stage 1 (this build)
  The driver registers with NDIS, maps BAR0, resets the 2200BG, reads the
  station MAC address from the serial EEPROM, logs it as
  "[IWI2200] [info] MAC = ..." and unmaps BAR0 again.  MiniportInitializeEx
  still returns NDIS_STATUS_NOT_SUPPORTED and the adapter stays down, so
  Device Manager shows "This device cannot start (Code 10)" - expected for
  milestone 1.  There is no DMA, firmware or 802.11 state machine yet, and
  Wi-Fi does not work.  No MMIO is retained after the probe.
  DriverEntry and Stage 1 also write Iwi2200DriverEntryRan, Iwi2200BuildStage,
  Iwi2200Stage1Result, Iwi2200Bar0Length and Iwi2200Mac into the service key;
  iwi2200-diag.exe shows them.
  The driver is UNSIGNED: setup.exe and install.bat enable test signing,
  stage the INF and call iwi2200-bind.exe.  Binding forces this package onto
  the adapter and replaces any driver already bound to it, including the
  working Microsoft/Intel NETw2v32 driver.  See docs/TEST_CHECKLIST.md.

  If you need working Wi-Fi now, use the Microsoft-signed Intel 9.1.2.10
  driver (NETw2v32) from the Microsoft Update Catalog instead; see
  docs/OFFICIAL_DRIVER_WIN7.md.  This project is still experimental.

Install with the graphical installer (recommended)
  1. Copy iwi2200-setup-$PRODUCT_VERSION.exe to the target machine and run it.
  2. Read the Stage 1 warning.  Leave "Enable test signing" and
     "Run the diagnostic tool" checked and click Next.
     The wizard copies the files to "C:\Program Files\iwi2200", enables test
     signing, stages the driver (pnputil -a), force-binds it to the 2200BG
     adapter (iwi2200-bind.exe), registers an entry in "Programs and Features"
     and creates Start Menu shortcuts.  Answer "Install this driver software
     anyway" when Windows asks about the unsigned driver.
  3. Reboot, then inspect the diagnostic window (or Start Menu - iwi2200 -
     Diagnostics).  "Uninstall" in the same menu removes the package and
     service; it does not remove the official Intel NETw2v32 package.
  Silent mode:  iwi2200-setup-$PRODUCT_VERSION.exe /S
                "C:\Program Files\iwi2200\uninstall.exe" /S
  /S suppresses the wizard pages, but Windows can still ask to confirm the
  unsigned driver; a failed bind still opens a message box.

Install on Windows 7 x86 with the scripts
  1. Copy this directory to the laptop (for example C:\iwi2200).
  2. Right click install.bat - "Run as administrator".  It enables test
     signing, stages iwi2200.inf and force-binds it to the adapter.
  3. Reboot.  Run iwi2200-diag.exe; [3a] must say DriverEntry ran: yes and
     [3b] should show Stage 1 result "ok" plus the MAC from the EEPROM.
     DebugView 5.x does not run on Windows 7; DebugView 4.81 or the
     registry markers may be used instead.
  4. Run iwi2200-report.exe (one-click zip) or collect-logs.bat and send the
     resulting archive/folder to the developer.

Rollback
  Start Menu -> iwi2200 -> Uninstall, or uninstall.bat
  bcdedit /set testsigning off
  Then install the official Intel 9.1.2.10 NETw2v32 driver again if needed.
EOF
chmod 644 "$DIST/README-INSTALL.txt"

step "build Windows installer (NSIS)"
if command -v makensis >/dev/null 2>&1; then
    makensis -V2 -INPUTCHARSET UTF8 -DDIST="$DIST" \
        -DPRODUCT_VERSION="$PRODUCT_VERSION" -DDRIVER_VERSION="$VERSION" \
        -DOUTFILE="$DIST/iwi2200-setup-$PRODUCT_VERSION.exe" \
        "$ROOT/installer/iwi2200.nsi" \
        || die "NSIS installer build failed"
    info "installer: dist/iwi2200-setup-$PRODUCT_VERSION.exe ($(stat -c '%s' "$DIST/iwi2200-setup-$PRODUCT_VERSION.exe") bytes)"
else
    info "makensis not found - installer skipped (run build/bootstrap_nsis.sh)"
fi

{
    echo "# sha256 of the package files"
    (cd "$DIST" && sha256sum iwi2200.sys iwi2200-x64.sys iwi2200.inf \
        iwi2200-diag.exe iwi2200-diag64.exe iwi2200-bind.exe \
        iwi2200-rootdev.exe iwi2200-uninstall.exe iwi2200-report.exe *.bat \
        README-INSTALL.txt)
    if [ -f "$DIST/iwi2200-setup-$PRODUCT_VERSION.exe" ]; then
        (cd "$DIST" && sha256sum "iwi2200-setup-$PRODUCT_VERSION.exe")
    fi
} >"$DIST/sha256sums.txt"

ARCHIVE="$DIST/iwi2200-ndis620-$VERSION.tar.gz"
PACKAGE_FILES=(iwi2200.sys iwi2200-x64.sys iwi2200.inf install.bat
    uninstall.bat collect-logs.bat iwi2200-bind.exe iwi2200-rootdev.exe
    iwi2200-uninstall.exe iwi2200-report.exe diagnostics.bat
    README-INSTALL.txt sha256sums.txt)
if [ -f "$DIST/iwi2200-diag.exe" ]; then
    PACKAGE_FILES+=(iwi2200-diag.exe iwi2200-diag64.exe)
fi
if [ -f "$DIST/iwi2200-setup-$PRODUCT_VERSION.exe" ]; then
    PACKAGE_FILES+=("iwi2200-setup-$PRODUCT_VERSION.exe")
fi
tar -czf "$ARCHIVE" -C "$DIST" "${PACKAGE_FILES[@]}"
info "archive: dist/$(basename "$ARCHIVE")"

# Windows users expect a zip; build it with stdlib only.
ZIP_VERSION="${VERSION%.0}"
ZIP_ARCHIVE="$DIST/iwi2200-$ZIP_VERSION-stage1.zip"
python3 - "$DIST" "$ZIP_ARCHIVE" "${PACKAGE_FILES[@]}" <<'PYEOF'
import os
import sys
import zipfile

dist, archive = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as bundle:
    for name in sys.argv[3:]:
        path = os.path.join(dist, name)
        if not os.path.isfile(path):
            raise SystemExit(f"missing package file: {path}")
        with open(path, "rb") as source:
            data = source.read()
        info = zipfile.ZipInfo(name, date_time=(2026, 12, 16, 0, 0, 0))
        info.compress_type = zipfile.ZIP_DEFLATED
        info.external_attr = 0o644 << 16
        bundle.writestr(info, data)
PYEOF
info "zip    : dist/$(basename "$ZIP_ARCHIVE")"

step "summary"
info "unit tests   : $([ "${SKIP_TESTS:-0}" = "1" ] && echo skipped || echo PASS)"
info "driver x86   : $(stat -c '%s' "$BUILD/sys_x86/iwi2200.sys") bytes"
info "driver x64   : $(stat -c '%s' "$BUILD/sys_x64/iwi2200.sys") bytes"
info "registers    : $(python3 "$ROOT/tools/verify_regs.py" | grep -E 'constants verified' | head -n 1)"
info "INF lint     : OK"
info "package      : $DIST"
printf '%sBUILD AND TEST OK%s\n' "$C_OK" "$C_OFF"
exit 0
