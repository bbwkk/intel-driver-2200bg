#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# build/bootstrap_nsis.sh - rootless NSIS (makensis) for building setup.exe.
#
# On a normal Ubuntu/Debian machine the only requirement is:
#
#     sudo apt-get install nsis
#
# In a sandbox without root this script downloads the Debian nsis and
# nsis-common packages into .toolchain/debs, extracts them into
# .toolchain/sysroot and writes a makensis wrapper to .toolchain/bin.  It is
# independent of build/bootstrap_toolchain.sh, so a missing NSIS does not
# force the 1 GB compiler toolchain to be unpacked again.
#
# Usage: ./build/bootstrap_nsis.sh
# ---------------------------------------------------------------------------
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TOOLCHAIN="$ROOT/.toolchain"
SUITE="${DEBIAN_SUITE:-bookworm}"
MIRROR="${DEBIAN_MIRROR:-https://deb.debian.org/debian}"

log() { printf '==> %s\n' "$*"; }
die() { printf 'ERROR: %s\n' "$*" >&2; exit 1; }

if command -v makensis >/dev/null 2>&1; then
    log "system makensis found: $(command -v makensis)"
    exit 0
fi
if [ -x "$TOOLCHAIN/bin/makensis" ]; then
    log "project-local makensis already present in .toolchain/bin"
    exit 0
fi

command -v python3 >/dev/null 2>&1 || die "python3 is required"
command -v dpkg-deb >/dev/null 2>&1 || die "dpkg-deb is required"
command -v lzma >/dev/null 2>&1 || true

mkdir -p "$TOOLCHAIN/debs" "$TOOLCHAIN/sysroot" "$TOOLCHAIN/bin"
INDEX="$TOOLCHAIN/debs/Packages.xz"

if [ ! -s "$INDEX" ]; then
    log "downloading package index ($SUITE/amd64)"
    INDEX="$INDEX" URL="$MIRROR/dists/$SUITE/main/binary-amd64/Packages.xz" \
        python3 - <<'PYEOF' || die "could not download the package index"
import os, urllib.request
url = os.environ["URL"]
out = os.environ["INDEX"]
with urllib.request.urlopen(url, timeout=180) as response:
    with open(out, "wb") as handle:
        while True:
            block = response.read(1 << 20)
            if not block:
                break
            handle.write(block)
PYEOF
fi

log "resolving nsis + nsis-common for $SUITE/amd64"
INDEX="$INDEX" MIRROR="$MIRROR" TOOLCHAIN="$TOOLCHAIN" python3 - <<'PYEOF'
import lzma, os, subprocess, urllib.request

index = os.environ["INDEX"]
mirror = os.environ["MIRROR"]
toolchain = os.environ["TOOLCHAIN"]
debs = os.path.join(toolchain, "debs")
root = os.path.join(toolchain, "sysroot")

raw = lzma.open(index, "rt", encoding="utf-8", errors="replace").read()
pkgs = {}
for block in raw.split("\n\n"):
    fields = {}
    current = None
    for line in block.split("\n"):
        if line[:1] in (" ", "\t") and current:
            fields[current] += " " + line.strip()
        elif ":" in line:
            key, value = line.split(":", 1)
            current = key.strip()
            fields[current] = value.strip()
    name = fields.get("Package")
    if name and fields.get("Architecture") in ("amd64", "all"):
        pkgs.setdefault(name, fields)

for name in ("nsis", "nsis-common"):
    if name not in pkgs:
        raise SystemExit(f"package {name} not found in the index")
    filename = pkgs[name]["Filename"]
    path = os.path.join(debs, os.path.basename(filename))
    if not os.path.exists(path):
        url = mirror + "/" + filename
        print("fetch", url)
        urllib.request.urlretrieve(url, path)
    subprocess.check_call(["dpkg-deb", "-x", path, root])
print("extracted nsis into", root)
PYEOF

SYSROOT="$TOOLCHAIN/sysroot"
[ -x "$SYSROOT/usr/bin/makensis" ] || die "makensis not found after extraction"

cat >"$TOOLCHAIN/bin/makensis" <<EOF
#!/bin/sh
R="$SYSROOT"
export LD_LIBRARY_PATH="\$R/usr/lib/x86_64-linux-gnu:\$R/lib/x86_64-linux-gnu\${LD_LIBRARY_PATH:+:\$LD_LIBRARY_PATH}"
export NSISDIR="\$R/usr/share/nsis"
exec "\$R/usr/bin/makensis" "\$@"
EOF
chmod +x "$TOOLCHAIN/bin/makensis"

log "done: $("$TOOLCHAIN/bin/makensis" -VERSION)"
echo
echo "Now run: ./build/build_and_test.sh"
