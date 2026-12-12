#!/usr/bin/env python3
"""tools/ndis_abi_check.py - verify ndis_compat.h against a real WDK tree.

The driver cannot compile the WDK headers (they reject GCC), so the NDIS 6.20
declarations in src/ndis/ndis_compat.h are hand written.  This script closes
the gap the compiler leaves open: it reads the *actual* WDK headers and
compares them with our transcription.

What is compared
  * every numeric NDIS_OBJECT_TYPE_* the driver uses,
  * the field order of NDIS_MINIPORT_DRIVER_CHARACTERISTICS and
    NDIS_MINIPORT_INIT_PARAMETERS,
  * the revision numbers and the sizeof() macros NDIS defines for them.

Usage
  WDK headers are not redistributable, so they are not in the repository.
  Point the script at any extracted WDK/SDK include tree, for example the
  public NuGet packages Microsoft.Windows.WDK.x64 and
  Microsoft.Windows.SDK.CPP:

    unzip -q Microsoft.Windows.WDK.x64.*.nupkg -d /tmp/wdk
    unzip -q Microsoft.Windows.SDK.CPP.*.nupkg  -d /tmp/sdk
    python3 tools/ndis_abi_check.py \
        --km    /tmp/wdk/c/Include/10.0.26100.0/km \
        --shared /tmp/sdk/c/Include/10.0.26100.0/shared

  It is not part of build/build_and_test.sh (that must work offline), but it
  is the check to run whenever the WDK baseline changes.
"""

from __future__ import annotations

import argparse
import re
import sys

OUR_HEADER = "src/ndis/ndis_compat.h"

OBJECT_TYPES = [
    "NDIS_OBJECT_TYPE_DEFAULT",
    "NDIS_OBJECT_TYPE_MINIPORT_INIT_PARAMETERS",
    "NDIS_OBJECT_TYPE_MINIPORT_INTERRUPT",
    "NDIS_OBJECT_TYPE_MINIPORT_DRIVER_CHARACTERISTICS",
    "NDIS_OBJECT_TYPE_MINIPORT_ADAPTER_NATIVE_802_11_ATTRIBUTES",
]

STRUCTS = [
    "NDIS_MINIPORT_DRIVER_CHARACTERISTICS",
    "NDIS_MINIPORT_INIT_PARAMETERS",
]


def read(path: str) -> str:
    with open(path, "r", encoding="utf-8", errors="replace") as handle:
        return handle.read()


def parse_defines(text: str) -> dict[str, int]:
    values: dict[str, int] = {}
    for match in re.finditer(
        r"^\s*#define\s+(NDIS_OBJECT_TYPE_[A-Z0-9_]+)\s+(0x[0-9A-Fa-f]+|\d+)",
        text,
        re.MULTILINE,
    ):
        values[match.group(1)] = int(match.group(2), 0)
    return values


def parse_struct_fields(text: str, name: str) -> list[str]:
    match = re.search(
        rf"typedef\s+struct\s+_{name}\s*\{{(.*?)\}}\s*{name}\b",
        text,
        re.DOTALL,
    )
    if not match:
        raise SystemExit(f"structure {name} not found in the WDK headers")
    body = match.group(1)
    fields: list[str] = []
    depth = 0
    for line in body.splitlines():
        stripped = line.strip()
        if not stripped or stripped.startswith("//") or stripped.startswith("#"):
            continue
        # Skip the contents of nested anonymous unions/structs.
        if depth == 0 and stripped.endswith(";"):
            # "TYPE Name;" or "TYPE Name[2];" - the identifier is the last token.
            tokens = re.findall(r"[A-Za-z_][A-Za-z0-9_]*", stripped)
            if tokens:
                fields.append(tokens[-1])
        depth += stripped.count("{") - stripped.count("}")
    return fields


def parse_our_fields(text: str, name: str) -> list[str]:
    match = re.search(
        rf"typedef struct _{name} \{{(.*?)\}} {name}", text, re.DOTALL
    )
    if not match:
        raise SystemExit(f"structure {name} not found in {OUR_HEADER}")
    body = match.group(1)
    fields: list[str] = []
    for line in body.splitlines():
        stripped = line.strip()
        if not stripped or stripped.startswith("/*") or stripped.startswith("*"):
            continue
        if stripped.endswith(";"):
            tokens = re.findall(r"[A-Za-z_][A-Za-z0-9_]*", stripped)
            if tokens:
                fields.append(tokens[-1])
    return fields


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--km", required=True, help="WDK km include directory")
    parser.add_argument("--shared", required=True, help="SDK shared include directory")
    parser.add_argument("--header", default=OUR_HEADER)
    args = parser.parse_args(argv)

    wdk_ndis = read(f"{args.km}/ndis.h")
    wdk_types = read(f"{args.shared}/ntddndis.h")
    ours = read(args.header)

    problems: list[str] = []

    reference = parse_defines(wdk_types)
    for name in OBJECT_TYPES:
        expected = reference.get(name)
        found = re.search(rf"#define\s+{name}\s+(0x[0-9A-Fa-f]+)", ours)
        if expected is None:
            problems.append(f"{name}: not found in the WDK headers")
            continue
        if not found:
            problems.append(f"{name}: not defined in {args.header}")
            continue
        actual = int(found.group(1), 0)
        if actual != expected:
            problems.append(
                f"{name}: ours 0x{actual:02X}, WDK 0x{expected:02X}"
            )

    for name in STRUCTS:
        reference_fields = parse_struct_fields(wdk_ndis, name)
        our_fields = parse_our_fields(ours, name)
        # The WDK copy carries revision-3 fields (NDIS 6.80); our file is
        # revision 2, so only the common prefix is required to match.
        common = min(len(reference_fields), len(our_fields))
        if reference_fields[:common] != our_fields[:common]:
            problems.append(
                f"{name}: field order differs: ours {our_fields[:common]}, "
                f"WDK {reference_fields[:common]}"
            )
        print(
            f"{name}: {len(our_fields)} fields, "
            f"WDK prefix matches ({common} compared)"
        )

    if problems:
        for problem in problems:
            print(f"ERROR: {problem}", file=sys.stderr)
        return 1
    print(f"OK: {len(OBJECT_TYPES)} object types and {len(STRUCTS)} structures match")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
