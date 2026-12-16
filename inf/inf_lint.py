#!/usr/bin/env python3
"""inf_lint.py - validate inf/iwi2200.inf without external dependencies.

The linter understands ASCII and UTF-16LE/BE INF files (BOM optional for
UTF-16LE/BE, detected heuristically) and checks the rules that matter for an
NDIS 6.20 Native 802.11 miniport INF:

  * required sections: [Version], [Manufacturer], [Strings],
    the .NTx86/.NTamd64 model sections, DDInstall and DDInstall.Services;
  * unique section names (case-insensitive);
  * every hardware ID is present in both architecture sections;
  * CopyFiles points at an existing file-list section that contains exactly
    iwi2200.sys;
  * ServiceBinary is %12%\\iwi2200.sys, ServiceType/StartType/ErrorControl are
    1/3/1, and the AddService name matches HKR,Ndi,Service and the binary name;
  * Ndi\\Interfaces UpperRange="ndis5" and LowerRange contains "wlan";
  * mandatory NDIS keys: *IfType=71, *MediaType=16, *PhysicalMediaType=9,
    *NdisVersion=0x00060014;
  * Class=Net, the Net class GUID, DriverVer MM/DD/YYYY,a.b.c.d;
  * CatalogFile is optional for the unsigned test package; if present, it
    must name iwi2200.cat and that file must exist next to the INF;
  * every %string% is defined in [Strings] and no [Strings] entry is empty,
    duplicated or unused.

The correct Native 802.11 media type is 16 (NdisMediumNative802_11), not 1:
per the NDIS_MEDIUM enumeration, 1 is NdisMedium802_5 (Token Ring).  The
literal value 1 is therefore reported as an error with an explanation.

Usage:
    python3 inf/inf_lint.py [INF_FILE] [--strict]

If INF_FILE is omitted, <script directory>/iwi2200.inf is used.  Relative
paths are tried against the current directory first and then against the
script directory, so the tool works from any cwd.

--strict turns warnings into errors.  Exit status is 0 when the file is clean
(or only has warnings without --strict), 1 otherwise.
"""

from __future__ import annotations

import argparse
import datetime as _dt
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path
from typing import Iterable, Optional

EXPECTED_HWID = r"PCI\VEN_8086&DEV_4220"
EXPECTED_HWID_NORM = EXPECTED_HWID.upper().replace(" ", "")
EXPECTED_SYS = "iwi2200.sys"
EXPECTED_SERVICE = "iwi2200"
EXPECTED_CLASS_GUID = "{4d36e972-e325-11ce-bfc1-08002be10318}"
EXPECTED_SERVICE_BINARY = r"%12%\iwi2200.sys"
EXPECTED_STRINGS = (
    "ProviderStr",
    "IntelStr",
    "IWI2200.DeviceDesc",
    "IWI2200.ServiceDesc",
    "DiskName",
)

# key -> (expected int, human readable meaning)
REQUIRED_NDIS_KEYS = {
    "*IfType": (71, "IF_TYPE_IEEE80211"),
    "*MediaType": (16, "NdisMediumNative802_11"),
    "*PhysicalMediaType": (9, "NdisPhysicalMediumNative802_11"),
    "*NdisVersion": (0x00060014, "NDIS 6.20"),
}

STRING_REF_RE = re.compile(r"(?<!%)%([^%\s]+)%(?!%)")
DRIVER_VER_RE = re.compile(
    r"^(?P<month>\d{2})/(?P<day>\d{2})/(?P<year>\d{4}),"
    r"(?P<a>\d+)\.(?P<b>\d+)\.(?P<c>\d+)\.(?P<d>\d+)$"
)


class InfError(Exception):
    """Raised when the INF cannot be decoded or parsed at all."""


@dataclass
class Line:
    text: str
    lineno: int


@dataclass
class Section:
    name: str
    header_line: int
    lines: list[Line] = field(default_factory=list)


@dataclass
class Problem:
    lineno: int
    message: str


def _strip_comment(text: str) -> str:
    """Remove an INF ';' comment, respecting double-quoted strings."""
    out: list[str] = []
    in_quotes = False
    for ch in text:
        if ch == '"':
            in_quotes = not in_quotes
            out.append(ch)
        elif ch == ";" and not in_quotes:
            break
        else:
            out.append(ch)
    return "".join(out).rstrip()


def _is_continued(text: str) -> bool:
    stripped = text.rstrip()
    if not stripped.endswith("\\"):
        return False
    # A trailing backslash inside a quoted string is data, not a continuation.
    return stripped.count('"') % 2 == 0


def _logical_lines(text: str) -> Iterable[tuple[int, str]]:
    """Yield (starting line number, comment-free logical line)."""
    raw = text.splitlines()
    index = 0
    while index < len(raw):
        start = index + 1
        line = _strip_comment(raw[index])
        while _is_continued(line) and index + 1 < len(raw):
            line = line.rstrip()[:-1].rstrip()
            index += 1
            line += " " + _strip_comment(raw[index]).strip()
        yield start, line
        index += 1


def decode_inf(data: bytes) -> tuple[str, str]:
    """Decode an INF payload; return (text, encoding label)."""
    if data.startswith(b"\xff\xfe"):
        try:
            return data[2:].decode("utf-16-le"), "UTF-16LE"
        except UnicodeDecodeError as exc:
            raise InfError(f"invalid UTF-16LE data: {exc}") from exc
    if data.startswith(b"\xfe\xff"):
        try:
            return data[2:].decode("utf-16-be"), "UTF-16BE"
        except UnicodeDecodeError as exc:
            raise InfError(f"invalid UTF-16BE data: {exc}") from exc
    if data.startswith(b"\xef\xbb\xbf"):
        try:
            return data[3:].decode("utf-8"), "UTF-8"
        except UnicodeDecodeError as exc:
            raise InfError(f"invalid UTF-8 data: {exc}") from exc

    if b"\x00" in data:
        # UTF-16 without BOM: decide endianness from NUL byte positions.
        sample = data[:8192]
        odd_nuls = sample[1::2].count(0)
        even_nuls = sample[0::2].count(0)
        threshold = max(4, len(sample) // 8)
        try:
            if odd_nuls >= threshold and odd_nuls > even_nuls * 2:
                return data.decode("utf-16-le"), "UTF-16LE (no BOM)"
            if even_nuls >= threshold and even_nuls > odd_nuls * 2:
                return data.decode("utf-16-be"), "UTF-16BE (no BOM)"
        except UnicodeDecodeError as exc:
            raise InfError(f"invalid UTF-16 data: {exc}") from exc
        raise InfError(
            "contains NUL bytes but is not recognisable as UTF-16; "
            "save the INF as ASCII or UTF-16LE with a BOM"
        )

    try:
        return data.decode("ascii"), "ASCII"
    except UnicodeDecodeError as exc:
        raise InfError(
            "is not ASCII and has no UTF-16 BOM "
            f"(first bad byte at offset {exc.start}); "
            "save the INF as ASCII or UTF-16LE with a BOM"
        ) from exc


def split_fields(text: str) -> list[str]:
    """Split an INF comma list, respecting double-quoted fields."""
    fields: list[str] = []
    buf: list[str] = []
    in_quotes = False
    for ch in text:
        if ch == '"':
            in_quotes = not in_quotes
            buf.append(ch)
        elif ch == "," and not in_quotes:
            fields.append("".join(buf).strip())
            buf = []
        else:
            buf.append(ch)
    fields.append("".join(buf).strip())
    return fields


def unquote(text: str) -> str:
    text = text.strip()
    if len(text) >= 2 and text[0] == '"' and text[-1] == '"':
        return text[1:-1]
    return text


def parse_int(text: str) -> Optional[int]:
    value = unquote(text).strip()
    if not value:
        return None
    try:
        if value.lower().startswith(("0x", "-0x", "+0x")):
            return int(value, 16)
        return int(value, 10)
    except ValueError:
        return None


def norm_hwid(text: str) -> str:
    return unquote(text).upper().replace(" ", "")


class Inf:
    """Parsed INF: sections + parse-level diagnostics."""

    def __init__(self, path: Path):
        self.path = path
        self.encoding = ""
        self.sections: dict[str, Section] = {}
        self.section_order: list[Section] = []
        self.parse_errors: list[Problem] = []
        self._load()

    def _load(self) -> None:
        try:
            data = self.path.read_bytes()
        except OSError as exc:
            raise InfError(f"cannot read file: {exc}") from exc
        text, self.encoding = decode_inf(data)

        current: Optional[Section] = None
        for lineno, raw in _logical_lines(text):
            line = raw.strip()
            if not line:
                if current is not None:
                    current.lines.append(Line("", lineno))
                continue

            if line.startswith("["):
                match = re.fullmatch(r"\[(.*)\]", line)
                if not match:
                    self.parse_errors.append(
                        Problem(lineno, f"malformed section header: {line!r}")
                    )
                    continue
                name = match.group(1).strip()
                if not name:
                    self.parse_errors.append(Problem(lineno, "empty section name"))
                    continue
                key = name.lower()
                if key in self.sections:
                    first = self.sections[key].header_line
                    self.parse_errors.append(
                        Problem(
                            lineno,
                            f"duplicate section [{name}] "
                            f"(first defined on line {first})",
                        )
                    )
                    # Keep the first definition; route subsequent lines into a
                    # throw-away section so they do not produce extra errors.
                    current = Section(name=name, header_line=lineno)
                    continue
                current = Section(name=name, header_line=lineno)
                self.sections[key] = current
                self.section_order.append(current)
                continue

            if current is None:
                self.parse_errors.append(
                    Problem(lineno, "text outside of any section")
                )
                continue
            current.lines.append(Line(line, lineno))

    def section(self, name: str) -> Optional[Section]:
        return self.sections.get(name.strip().lower())

    def key_values(self, section: Section) -> Iterable[tuple[str, str, int]]:
        for line in section.lines:
            if not line.text or "=" not in line.text:
                continue
            key, _, value = line.text.partition("=")
            key = key.strip()
            if not key:
                continue
            yield key, value.strip(), line.lineno


class Linter:
    def __init__(self, inf: Inf, strict: bool = False):
        self.inf = inf
        self.strict = strict
        self.errors: list[Problem] = list(inf.parse_errors)
        self.warnings: list[Problem] = []
        self.install_sections: list[str] = []
        self._addreg_cache: dict[str, dict[str, tuple[str, int]]] = {}

    # -- diagnostics -------------------------------------------------------
    def error(self, lineno: int, message: str) -> None:
        self.errors.append(Problem(lineno, message))

    def warn(self, lineno: int, message: str) -> None:
        self.warnings.append(Problem(lineno, message))

    def require_section(self, name: str, lineno: int = 0) -> Optional[Section]:
        section = self.inf.section(name)
        if section is None:
            self.error(lineno, f"missing required section [{name}]")
        return section

    # -- checks ------------------------------------------------------------
    def run(self) -> None:
        self.check_required_sections()
        self.check_version()
        self.check_manufacturer_and_models()
        self.check_installs()
        self.check_strings()
        self.check_control_flags()
        self._sort_problems()
        if self.strict:
            for warning in self.warnings:
                self.errors.append(
                    Problem(
                        warning.lineno,
                        warning.message + " (warning treated as error)",
                    )
                )
            self.warnings = []
            self._sort_problems()

    def _sort_problems(self) -> None:
        self.errors.sort(key=lambda p: (p.lineno, p.message))
        self.warnings.sort(key=lambda p: (p.lineno, p.message))

    def check_required_sections(self) -> None:
        for name in ("Version", "Manufacturer", "Strings"):
            self.require_section(name)

    def check_version(self) -> None:
        section = self.inf.section("Version")
        if section is None:
            return
        values: dict[str, tuple[str, int]] = {}
        for key, value, lineno in self.inf.key_values(section):
            lkey = key.lower()
            if lkey in values:
                self.warn(lineno, f"duplicate [Version] entry '{key}'")
                continue
            values[lkey] = (value, lineno)

        def require(key: str) -> Optional[str]:
            item = values.get(key.lower())
            if item is None:
                self.error(section.header_line, f"[Version] is missing '{key}'")
                return None
            return unquote(item[0])

        signature = require("Signature")
        if signature is not None and signature != "$Windows NT$":
            self.error(
                values["signature"][1],
                'Signature must be "$Windows NT$"',
            )

        klass = require("Class")
        if klass is not None and klass.lower() != "net":
            self.error(values["class"][1], "Class must be Net")

        guid = require("ClassGUID")
        if guid is not None and guid.lower() != EXPECTED_CLASS_GUID:
            self.error(
                values["classguid"][1],
                f"ClassGUID must be {EXPECTED_CLASS_GUID} (Net class)",
            )

        provider = require("Provider")
        if provider is not None and not provider.strip():
            self.error(values["provider"][1], "Provider must not be empty")

        driver_ver = require("DriverVer")
        if driver_ver is not None:
            match = DRIVER_VER_RE.fullmatch(driver_ver)
            if match is None:
                self.error(
                    values["driverver"][1],
                    "DriverVer must use MM/DD/YYYY,a.b.c.d "
                    f"(got {driver_ver!r})",
                )
            else:
                try:
                    _dt.date(
                        int(match.group("year")),
                        int(match.group("month")),
                        int(match.group("day")),
                    )
                except ValueError:
                    self.error(
                        values["driverver"][1],
                        f"DriverVer contains an invalid date: {driver_ver!r}",
                    )

        catalog_item = values.get("catalogfile")
        if catalog_item is not None:
            catalog = unquote(catalog_item[0])
            if catalog.lower() != "iwi2200.cat":
                self.error(
                    catalog_item[1],
                    "CatalogFile must be iwi2200.cat",
                )
            elif not (self.inf.path.parent / catalog).is_file():
                self.error(
                    catalog_item[1],
                    f"CatalogFile names {catalog}, but that file is missing "
                    "next to the INF (ship the signature or remove the line)",
                )

        pnp_lockdown = require("PnpLockdown")
        if pnp_lockdown is not None and pnp_lockdown.strip() != "1":
            self.error(
                values["pnplockdown"][1],
                "PnpLockdown must be 1",
            )

    def check_manufacturer_and_models(self) -> None:
        manufacturer = self.inf.section("Manufacturer")
        if manufacturer is None:
            return

        declared: dict[str, list[str]] = {"x86": [], "amd64": []}
        model_sections: list[tuple[str, int]] = []
        for key, value, lineno in self.inf.key_values(manufacturer):
            if not (key.startswith("%") and key.endswith("%")):
                self.warn(
                    lineno,
                    f"[Manufacturer] display name '{key}' is not a %string%",
                )
            fields = split_fields(value)
            base = unquote(fields[0]).strip()
            if not base:
                self.error(lineno, "[Manufacturer] entry has no model section")
                continue
            decorations = [unquote(f).strip() for f in fields[1:] if f.strip()]
            if not decorations:
                model_sections.append((base, lineno))
                continue
            for decoration in decorations:
                full = f"{base}.{decoration}"
                model_sections.append((full, lineno))
                lower = decoration.lower()
                if lower.startswith("ntx86"):
                    declared["x86"].append(full)
                elif lower.startswith("ntamd64"):
                    declared["amd64"].append(full)
                else:
                    self.warn(
                        lineno,
                        f"unknown [Manufacturer] decoration '{decoration}'",
                    )

        for arch, label in (("x86", ".NTx86"), ("amd64", ".NTamd64")):
            if not declared[arch]:
                self.error(
                    manufacturer.header_line,
                    f"[Manufacturer] does not declare a {label} section",
                )

        for name, lineno in model_sections:
            if self.inf.section(name) is None:
                self.error(lineno, f"model section [{name}] does not exist")

        arch_hwids: dict[str, dict[str, tuple[str, int]]] = {
            "x86": {},
            "amd64": {},
        }
        arch_header: dict[str, int] = {"x86": 0, "amd64": 0}
        installs: list[str] = []

        for arch in ("x86", "amd64"):
            for section_name in declared[arch]:
                section = self.inf.section(section_name)
                if section is None:
                    continue
                arch_header[arch] = section.header_line
                count = 0
                for key, value, lineno in self.inf.key_values(section):
                    fields = split_fields(value)
                    if len(fields) < 2:
                        self.warn(
                            lineno,
                            f"model entry '{key}' has no hardware ID",
                        )
                        continue
                    install = unquote(fields[0]).strip()
                    if not install:
                        self.error(lineno, "model entry has no install section")
                        continue
                    if install not in installs:
                        installs.append(install)
                    if self.inf.section(install) is None:
                        self.error(
                            lineno,
                            f"install section [{install}] does not exist",
                        )
                        continue
                    for raw_hwid in fields[1:]:
                        hwid = unquote(raw_hwid).strip()
                        if not hwid:
                            continue
                        count += 1
                        arch_hwids[arch][norm_hwid(hwid)] = (hwid, lineno)
                if count == 0:
                    self.error(
                        section.header_line,
                        f"section [{section.name}] contains no hardware IDs",
                    )

        all_hwids = set(arch_hwids["x86"]) | set(arch_hwids["amd64"])
        for hwid in sorted(all_hwids):
            present = arch_hwids["x86"].get(hwid) or arch_hwids["amd64"].get(hwid)
            assert present is not None
            raw, lineno = present
            if hwid not in arch_hwids["x86"]:
                self.error(
                    lineno,
                    f"hardware ID {raw} is missing from the .NTx86 section",
                )
            if hwid not in arch_hwids["amd64"]:
                self.error(
                    lineno,
                    f"hardware ID {raw} is missing from the .NTamd64 section",
                )

        if EXPECTED_HWID_NORM not in arch_hwids["x86"]:
            self.error(
                arch_header["x86"] or manufacturer.header_line,
                f"required hardware ID {EXPECTED_HWID} is missing from "
                "the .NTx86 section",
            )
        if EXPECTED_HWID_NORM not in arch_hwids["amd64"]:
            self.error(
                arch_header["amd64"] or manufacturer.header_line,
                f"required hardware ID {EXPECTED_HWID} is missing from "
                "the .NTamd64 section",
            )

        self.install_sections = installs

    def _dd_values(self, section: Section) -> dict[str, tuple[str, int]]:
        values: dict[str, tuple[str, int]] = {}
        for key, value, lineno in self.inf.key_values(section):
            lkey = key.lower()
            if lkey in values:
                self.warn(lineno, f"duplicate [{section.name}] entry '{key}'")
                continue
            values[lkey] = (value, lineno)
        return values

    def check_installs(self) -> None:
        if not self.install_sections:
            self.error(0, "no DDInstall section is referenced by any model entry")
            return
        for install in self.install_sections:
            section = self.inf.section(install)
            if section is None:
                continue  # already reported
            values = self._dd_values(section)
            self._check_characteristics(section, values)
            self._check_ndis_keys(section, values)
            self._check_addreg_and_ndi(section, values)
            self._check_copy_files(section, values)
            self._check_services(install, section)

    def _check_characteristics(
        self,
        section: Section,
        values: dict[str, tuple[str, int]],
    ) -> None:
        characteristics = values.get("characteristics")
        if characteristics is None:
            self.error(section.header_line, f"[{section.name}] is missing Characteristics")
        else:
            value, lineno = characteristics
            parsed = parse_int(value)
            if parsed != 0x84:
                self.error(
                    lineno,
                    "Characteristics must be 0x84 "
                    "(NCF_PHYSICAL | NCF_HAS_UI)",
                )

        bus_type = values.get("bustype")
        if bus_type is None:
            self.error(section.header_line, f"[{section.name}] is missing BusType")
        else:
            value, lineno = bus_type
            if parse_int(value) != 5:
                self.error(lineno, "BusType must be 5 (PCI)")

    def _check_ndis_keys(
        self,
        section: Section,
        values: dict[str, tuple[str, int]],
    ) -> None:
        for key, (expected, meaning) in REQUIRED_NDIS_KEYS.items():
            item = values.get(key.lower())
            if item is None:
                self.error(
                    section.header_line,
                    f"[{section.name}] is missing mandatory {key}",
                )
                continue
            value, lineno = item
            parsed = parse_int(value)
            if parsed is None:
                self.error(lineno, f"{key} is not an integer: {value!r}")
                continue
            if parsed != expected:
                message = f"{key} must be {expected} ({meaning}), got {value}"
                if key == "*MediaType" and parsed == 1:
                    message += (
                        "; 1 is NdisMedium802_5 (Token Ring), not "
                        "NdisMediumNative802_11"
                    )
                self.error(lineno, message)

    def _referenced_sections(
        self,
        key: str,
        value: str,
        lineno: int,
    ) -> list[Section]:
        result: list[Section] = []
        for raw_name in split_fields(value):
            name = unquote(raw_name).strip()
            if not name:
                continue
            section = self.inf.section(name)
            if section is None:
                self.error(lineno, f"{key} references missing section [{name}]")
                continue
            result.append(section)
        return result

    def _check_addreg_and_ndi(
        self,
        section: Section,
        values: dict[str, tuple[str, int]],
    ) -> None:
        addreg = values.get("addreg")
        if addreg is None:
            self.error(section.header_line, f"[{section.name}] is missing AddReg")
            return
        value, lineno = addreg
        addreg_sections = self._referenced_sections("AddReg", value, lineno)
        if not addreg_sections:
            self.error(lineno, "AddReg does not reference any section")

        registry = self._collect_registry(addreg_sections)
        self._addreg_cache[section.name.lower()] = registry

        ndi_service = registry.get("ndi|service")
        if ndi_service is None:
            self.error(
                section.header_line,
                "missing HKR,Ndi,Service (service name for the Ndi key)",
            )

        upper = registry.get("ndi\\interfaces|upperrange")
        if upper is None:
            self.error(
                section.header_line,
                'missing HKR,Ndi\\Interfaces,UpperRange (expected "ndis5")',
            )
        elif unquote(upper[0]).strip().lower() != "ndis5":
            self.error(
                upper[1],
                f'Ndi\\Interfaces UpperRange must be "ndis5" '
                f"(got {upper[0]!r})",
            )

        lower = registry.get("ndi\\interfaces|lowerrange")
        if lower is None:
            self.error(
                section.header_line,
                'missing HKR,Ndi\\Interfaces,LowerRange (expected "wlan")',
            )
        else:
            ranges = [
                part.strip().lower()
                for part in unquote(lower[0]).split(",")
                if part.strip()
            ]
            if "wlan" not in ranges:
                self.error(
                    lower[1],
                    'Ndi\\Interfaces LowerRange must contain "wlan" '
                    f"(got {lower[0]!r})",
                )

    def _collect_registry(
        self,
        sections: list[Section],
    ) -> dict[str, tuple[str, int]]:
        """Return {'subkey|valuename': (data, line)} for HKR AddReg entries."""
        registry: dict[str, tuple[str, int]] = {}
        for section in sections:
            for line in section.lines:
                if not line.text.strip():
                    continue
                fields = split_fields(line.text)
                if len(fields) < 5:
                    continue
                root = unquote(fields[0]).strip()
                subkey = unquote(fields[1]).strip()
                name = unquote(fields[2]).strip()
                data = unquote(fields[4]).strip()
                if root.upper() != "HKR":
                    continue
                key = f"{subkey.lower()}|{name.lower()}"
                if key in registry:
                    self.warn(
                        line.lineno,
                        f"duplicate registry value {subkey},{name}",
                    )
                    continue
                registry[key] = (data, line.lineno)
        return registry

    def _check_copy_files(
        self,
        section: Section,
        values: dict[str, tuple[str, int]],
    ) -> None:
        copy_files = values.get("copyfiles")
        if copy_files is None:
            self.error(section.header_line, f"[{section.name}] is missing CopyFiles")
            return
        value, lineno = copy_files
        copy_sections = self._referenced_sections("CopyFiles", value, lineno)
        if not copy_sections:
            self.error(lineno, "CopyFiles does not reference any section")
            return

        files: list[tuple[str, int]] = []
        for file_section in copy_sections:
            for line in file_section.lines:
                if not line.text.strip():
                    continue
                if "=" in line.text:
                    self.warn(
                        line.lineno,
                        f"unexpected key=value line in file-list "
                        f"section [{file_section.name}]",
                    )
                    continue
                filename = unquote(split_fields(line.text)[0]).strip()
                if filename:
                    files.append((filename, line.lineno))

        if len(files) != 1:
            self.error(
                lineno,
                f"CopyFiles must list exactly one file ({EXPECTED_SYS}), "
                f"found {len(files)}",
            )
        elif files[0][0].lower() != EXPECTED_SYS:
            self.error(
                files[0][1],
                f"CopyFiles must copy {EXPECTED_SYS}, got {files[0][0]!r}",
            )

        self._check_source_disks()
        self._check_destination_dirs(copy_sections)

    def _check_source_disks(self) -> None:
        source_names = self.inf.section("SourceDisksNames")
        if source_names is None:
            self.warn(0, "missing [SourceDisksNames] section")
        source_files = self.inf.section("SourceDisksFiles")
        if source_files is None:
            self.warn(0, "missing [SourceDisksFiles] section")
            return
        names = {
            unquote(key).strip().lower()
            for key, _value, _lineno in self.inf.key_values(source_files)
        }
        if EXPECTED_SYS not in names:
            self.warn(
                source_files.header_line,
                f"[SourceDisksFiles] does not list {EXPECTED_SYS}",
            )

    def _check_destination_dirs(self, copy_sections: list[Section]) -> None:
        section = self.inf.section("DestinationDirs")
        if section is None:
            self.warn(0, "missing [DestinationDirs] section")
            return

        mapping: dict[str, tuple[str, int]] = {}
        for key, value, lineno in self.inf.key_values(section):
            mapping[key.lower()] = (value, lineno)

        for file_section in copy_sections:
            item = mapping.get(file_section.name.lower()) or mapping.get(
                "defaultdestdir"
            )
            if item is None:
                self.warn(
                    section.header_line,
                    f"[DestinationDirs] has no destination for "
                    f"[{file_section.name}]",
                )
                continue
            value, lineno = item
            dirid = parse_int(split_fields(value)[0])
            if dirid != 12:
                self.error(
                    lineno,
                    "CopyFiles destination must be 12 (drivers directory) "
                    f"to match ServiceBinary %12%...; got {value!r}",
                )

    def _check_services(self, install: str, install_section: Section) -> None:
        services_name = f"{install}.Services"
        services = self.inf.section(services_name)
        if services is None:
            self.error(
                install_section.header_line,
                f"missing required section [{services_name}]",
            )
            return

        add_services: list[tuple[str, str, int]] = []
        for key, value, lineno in self.inf.key_values(services):
            if key.lower() != "addservice":
                continue
            fields = split_fields(value)
            if len(fields) < 3:
                self.error(
                    lineno,
                    "AddService requires: name, flags, service-section",
                )
                continue
            service_name = unquote(fields[0]).strip()
            service_section = unquote(fields[2]).strip()
            add_services.append((service_name, service_section, lineno))

        if not add_services:
            self.error(services.header_line, f"[{services_name}] has no AddService")
            return
        if len(add_services) > 1:
            self.warn(
                services.header_line,
                f"[{services_name}] has more than one AddService",
            )

        registry = self._addreg_cache.get(install_section.name.lower(), {})
        ndi_service = registry.get("ndi|service")

        for service_name, service_section_name, lineno in add_services:
            service_section = self.inf.section(service_section_name)
            if service_section is None:
                self.error(
                    lineno,
                    f"AddService references missing section "
                    f"[{service_section_name}]",
                )
                continue
            values = self._dd_values(service_section)

            for key, expected in (
                ("servicetype", 1),
                ("starttype", 3),
                ("errorcontrol", 1),
            ):
                item = values.get(key)
                if item is None:
                    self.error(
                        service_section.header_line,
                        f"[{service_section.name}] is missing {key}",
                    )
                elif parse_int(item[0]) != expected:
                    self.error(
                        item[1],
                        f"{key} must be {expected} (got {item[0]!r})",
                    )

            display = values.get("displayname")
            if display is None:
                self.warn(
                    service_section.header_line,
                    f"[{service_section.name}] has no DisplayName",
                )

            binary = values.get("servicebinary")
            if binary is None:
                self.error(
                    service_section.header_line,
                    f"[{service_section.name}] is missing ServiceBinary",
                )
                continue
            binary_value, binary_lineno = binary
            normalized = unquote(binary_value).replace("/", "\\").lower()
            if normalized != EXPECTED_SERVICE_BINARY.lower():
                self.error(
                    binary_lineno,
                    "ServiceBinary must be "
                    f"{EXPECTED_SERVICE_BINARY} (got {binary_value})",
                )
            binary_stem = normalized.rsplit("\\", 1)[-1]
            if binary_stem.endswith(".sys"):
                binary_stem = binary_stem[:-4]

            if ndi_service is None:
                self.error(
                    lineno,
                    "cannot verify AddService: HKR,Ndi,Service is missing",
                )
            elif unquote(ndi_service[0]).strip().lower() != service_name.lower():
                self.error(
                    lineno,
                    f"AddService name {service_name!r} does not match "
                    f"HKR,Ndi,Service {ndi_service[0]!r}",
                )

            if binary_stem != service_name.lower():
                self.error(
                    binary_lineno,
                    f"AddService name {service_name!r} does not match "
                    f"ServiceBinary file {binary_stem!r}",
                )

            if service_name.lower() != EXPECTED_SERVICE:
                self.error(
                    lineno,
                    f"AddService name must be {EXPECTED_SERVICE!r}",
                )

    def check_strings(self) -> None:
        section = self.inf.section("Strings")
        if section is None:
            return

        strings: dict[str, tuple[str, str, int]] = {}
        seen_lines: dict[str, int] = {}
        for line in section.lines:
            if not line.text.strip():
                self.warn(line.lineno, "empty line in [Strings]")
                continue
            if "=" not in line.text:
                self.error(
                    line.lineno,
                    f"invalid [Strings] entry: {line.text!r}",
                )
                continue
            key, _, value = line.text.partition("=")
            key = key.strip()
            value = value.strip()
            if not key:
                self.error(line.lineno, "[Strings] entry has no name")
                continue
            if not value:
                self.error(line.lineno, f"[Strings] entry {key!r} has no value")
                continue
            if not (value.startswith('"') and value.endswith('"')) or len(value) < 2:
                self.warn(
                    line.lineno,
                    f"[Strings] value for {key!r} is not double-quoted",
                )
            if unquote(value) == "":
                self.error(line.lineno, f"[Strings] entry {key!r} is empty")

            lkey = key.lower()
            if lkey in strings:
                self.error(
                    line.lineno,
                    f"duplicate [Strings] entry {key!r} "
                    f"(first defined on line {strings[lkey][2]})",
                )
                continue
            normalized_line = re.sub(r"\s+", " ", line.text).strip().lower()
            if normalized_line in seen_lines:
                self.error(
                    line.lineno,
                    "duplicate [Strings] line "
                    f"(first seen on line {seen_lines[normalized_line]})",
                )
            else:
                seen_lines[normalized_line] = line.lineno
            strings[lkey] = (key, value, line.lineno)

        for required in EXPECTED_STRINGS:
            if required.lower() not in strings:
                self.error(
                    section.header_line,
                    f"missing required string %{required}%",
                )

        used: set[str] = set()
        for current in self.inf.section_order:
            for line in current.lines:
                for match in STRING_REF_RE.finditer(line.text):
                    name = match.group(1)
                    if name.isdigit():
                        # %12%, %13%, ... are DIRIDs, not strings.
                        continue
                    used.add(name.lower())
                    if name.lower() not in strings:
                        self.error(
                            line.lineno,
                            f"undefined string %{name}%",
                        )

        for lkey, (name, _value, lineno) in strings.items():
            if lkey not in used:
                self.warn(
                    lineno,
                    f"[Strings] entry %{name}% is never used",
                )

    def check_control_flags(self) -> None:
        section = self.inf.section("ControlFlags")
        if section is None:
            self.warn(0, "missing [ControlFlags] with ExcludeFromSelect")
            return
        values = [
            unquote(value).strip()
            for key, value, _lineno in self.inf.key_values(section)
            if key.lower() == "excludefromselect"
        ]
        joined = ",".join(values).upper().replace(" ", "")
        if EXPECTED_HWID_NORM not in joined:
            self.warn(
                section.header_line,
                f"[ControlFlags] ExcludeFromSelect does not list "
                f"{EXPECTED_HWID}",
            )

    # -- reporting ---------------------------------------------------------
    def report(self) -> int:
        self._sort_problems()
        name = self.inf.path.name
        for problem in self.errors:
            location = f"{name}:{problem.lineno}" if problem.lineno else name
            print(f"{location}: error: {problem.message}")
        for problem in self.warnings:
            location = f"{name}:{problem.lineno}" if problem.lineno else name
            print(f"{location}: warning: {problem.message}")

        if self.errors:
            print(
                f"{name}: {len(self.errors)} error(s), "
                f"{len(self.warnings)} warning(s)"
            )
            return 1
        print(f"{name}: OK ({len(self.warnings)} warning(s))")
        return 0


def resolve_target(argument: Optional[str]) -> Path:
    script_dir = Path(__file__).resolve().parent
    if argument is None:
        return script_dir / "iwi2200.inf"
    candidate = Path(argument)
    if candidate.is_absolute():
        return candidate
    if candidate.exists():
        return candidate.resolve()
    alternative = script_dir / candidate
    if alternative.exists():
        return alternative.resolve()
    return candidate.resolve()


def main(argv: Optional[list[str]] = None) -> int:
    parser = argparse.ArgumentParser(
        prog="inf_lint.py",
        description="Lint the iwi2200 NDIS 6.20 Native 802.11 INF file.",
    )
    parser.add_argument(
        "inf_file",
        nargs="?",
        help="INF to check (default: <script dir>/iwi2200.inf)",
    )
    parser.add_argument(
        "--strict",
        action="store_true",
        help="treat warnings as errors",
    )
    args = parser.parse_args(argv)

    target = resolve_target(args.inf_file)
    try:
        inf = Inf(target)
    except InfError as exc:
        print(f"{target.name}: error: {exc}", file=sys.stderr)
        return 1

    linter = Linter(inf, strict=args.strict)
    linter.run()
    return linter.report()


if __name__ == "__main__":
    raise SystemExit(main())
