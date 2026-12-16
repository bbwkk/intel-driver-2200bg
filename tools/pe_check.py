#!/usr/bin/env python3
"""tools/pe_check.py - sanity checks on the built iwi2200.sys.

The Windows kernel only loads a PE image whose subsystem is NATIVE and whose
imports resolve to kernel modules.  MinGW happily produces a GUI or console
image if the link flags are wrong, and a wrong entry point symbol only fails
at load time on the laptop - which is exactly what we cannot debug remotely.
This script checks the resulting file instead:

  * machine type (x86 / x64) matches the requested architecture,
  * subsystem is NATIVE (1), not console/GUI,
  * the image is a DLL, not an EXE,
  * every expected import (ndis.sys, ntoskrnl.exe) is present,
  * nothing unexpected is imported (no msvcrt, no user32).

Pure stdlib, no external tools, so it also works in the rootless sandbox.
"""

from __future__ import annotations

import argparse
import struct
import sys

MACHINES = {
    0x014C: "x86",
    0x8664: "x64",
}

SUBSYSTEMS = {
    1: "native",
    2: "windows-gui",
    3: "windows-console",
    9: "windows-ce",
    10: "efi-application",
}

IMAGE_FILE_DLL = 0x2000


class PEError(Exception):
    pass


class PEImage:
    def __init__(self, data: bytes) -> None:
        self.data = data
        if len(data) < 0x40 or data[:2] != b"MZ":
            raise PEError("not an MZ executable")
        lfanew = struct.unpack_from("<I", data, 0x3C)[0]
        if lfanew + 24 > len(data) or data[lfanew : lfanew + 4] != b"PE\0\0":
            raise PEError("missing PE signature")
        self.coff = lfanew + 4
        (self.machine, self.section_count, _, _, _, self.optional_size,
         self.characteristics) = struct.unpack_from("<HHIIIHH", data, self.coff)
        self.optional = self.coff + 20
        self.magic = struct.unpack_from("<H", data, self.optional)[0]
        if self.magic not in (0x10B, 0x20B):
            raise PEError(f"unknown optional header magic 0x{self.magic:04x}")
        self.is_64 = self.magic == 0x20B
        self.entry_point = struct.unpack_from("<I", data, self.optional + 16)[0]
        self.image_base = struct.unpack_from(
            "<Q" if self.is_64 else "<I", data, self.optional + 24
        )[0]
        self.subsystem = struct.unpack_from("<H", data, self.optional + 68)[0]
        self._sections = self._read_sections()

    def _read_sections(self):
        section_table = self.optional + self.optional_size
        sections = []
        for index in range(self.section_count):
            offset = section_table + index * 40
            if offset + 40 > len(self.data):
                raise PEError("truncated section table")
            name = self.data[offset : offset + 8].rstrip(b"\0").decode("ascii", "replace")
            size = struct.unpack_from("<I", self.data, offset + 8)[0]  # virtual size
            rva = struct.unpack_from("<I", self.data, offset + 12)[0]
            raw_size = struct.unpack_from("<I", self.data, offset + 16)[0]
            raw_ptr = struct.unpack_from("<I", self.data, offset + 20)[0]
            sections.append((name, rva, size, raw_ptr, raw_size))
        return sections

    def _rva_to_offset(self, rva: int) -> int:
        for _name, section_rva, virtual_size, raw_ptr, raw_size in self._sections:
            span = max(virtual_size, raw_size)
            if section_rva <= rva < section_rva + span:
                return raw_ptr + (rva - section_rva)
        raise PEError(f"RVA 0x{rva:x} is not backed by any section")

    def _cstring(self, rva: int) -> str:
        offset = self._rva_to_offset(rva)
        end = self.data.find(b"\0", offset)
        if end < 0:
            raise PEError("unterminated string in import table")
        return self.data[offset:end].decode("ascii", "replace")

    def imports(self) -> list[str]:
        # Data directories start right after the fixed part of the optional
        # header: 96 bytes for PE32, 112 bytes for PE32+.
        directories = self.optional + (112 if self.is_64 else 96)
        import_rva = struct.unpack_from("<I", self.data, directories + 8)[0]
        if import_rva == 0:
            return []
        offset = self._rva_to_offset(import_rva)
        names = []
        while True:
            (original_first_thunk, _stamp, _chain, name_rva, first_thunk) = struct.unpack_from(
                "<IIIII", self.data, offset
            )
            if original_first_thunk == 0 and name_rva == 0 and first_thunk == 0:
                break
            names.append(self._cstring(name_rva))
            offset += 20
            if offset + 20 > len(self.data):
                raise PEError("truncated import descriptor table")
        return names


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description="check a built kernel driver image")
    parser.add_argument("image")
    parser.add_argument("--expect-machine", choices=sorted(MACHINES.values()))
    parser.add_argument("--expect-import", action="append", default=[])
    parser.add_argument("--expect-subsystem", default="native")
    parser.add_argument("--allow-empty-imports", action="store_true",
                        help="the inert build links no NDIS import")
    parser.add_argument("--user-mode", action="store_true",
                        help="check a console EXE instead of a kernel driver")
    args = parser.parse_args(argv)

    with open(args.image, "rb") as handle:
        pe = PEImage(handle.read())

    problems: list[str] = []

    machine = MACHINES.get(pe.machine, f"0x{pe.machine:04x}")
    if args.expect_machine and machine != args.expect_machine:
        problems.append(f"machine is {machine}, expected {args.expect_machine}")

    subsystem = SUBSYSTEMS.get(pe.subsystem, f"0x{pe.subsystem:x}")
    if subsystem != args.expect_subsystem:
        problems.append(f"subsystem is {subsystem}, expected {args.expect_subsystem}")

    if args.user_mode:
        if pe.characteristics & IMAGE_FILE_DLL:
            problems.append("image is marked as a DLL, expected a console EXE")
    elif not pe.characteristics & IMAGE_FILE_DLL:
        problems.append("image is not marked as a DLL")

    if pe.entry_point == 0:
        problems.append("entry point is zero")

    imports = pe.imports()
    lowered = {name.lower() for name in imports}
    for expected in args.expect_import:
        if expected.lower() not in lowered:
            problems.append(f"missing import {expected} (have: {', '.join(imports) or 'none'})")

    if args.user_mode:
        allowed = {
            "kernel32.dll", "advapi32.dll", "setupapi.dll", "user32.dll",
            "version.dll", "msvcrt.dll", "ntdll.dll", "cfgmgr32.dll",
            "ole32.dll", "shell32.dll", "powrprof.dll", "newdev.dll",
        }
    else:
        allowed = {"ndis.sys", "ntoskrnl.exe", "hal.dll"}
    unexpected = sorted(lowered - {item.lower() for item in args.expect_import} - allowed)
    if unexpected:
        problems.append(f"unexpected imports: {', '.join(unexpected)}")

    if not imports and not args.allow_empty_imports:
        problems.append("no imports at all - the driver would not call anything")

    summary = (
        f"{args.image}: {machine}, subsystem {subsystem}, "
        f"{len(imports)} import(s): {', '.join(imports) or 'none'}"
    )
    if problems:
        print(f"{summary}", file=sys.stderr)
        for problem in problems:
            print(f"  ERROR: {problem}", file=sys.stderr)
        return 1
    print(summary)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
