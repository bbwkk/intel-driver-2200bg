#!/usr/bin/env python3
"""Mechanically verify src/hal/iwi_regs.h against the iwi(4) reference.

Every numeric constant in our header is checked against the canonical
#define of the same name in docs/reference/iwi/if_iwireg.h.  Values that
are not #defines in the reference are handled in one of two ways:

  * LAYOUT  - byte sizes/offsets computed from the packed struct
              definitions (struct iwi_hdr, iwi_frame, iwi_cmd_desc,
              iwi_tx_desc) found in the same reference header;
  * ALLOWLIST - the two values taken from if_iwi.c (RX ring slot stride
              and descriptor DMA alignment), with their evidence.

Running it:  python3 tools/verify_regs.py
Exit status: 0 if everything matches, 1 on any mismatch/missing value.

No third-party modules; paths resolve relative to this file, so it can
be run from any working directory.
"""

import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
HEADER = os.path.join(ROOT, "src", "hal", "iwi_regs.h")
REFERENCE = os.path.join(ROOT, "docs", "reference", "iwi", "if_iwireg.h")

# Our name -> reference #define name.  All names are kept identical to
# iwi(4) so the mapping is easy to audit, but it is spelled out rather
# than assumed.
MAPPING = {
    "IWI_CSR_INTR": "IWI_CSR_INTR",
    "IWI_CSR_INTR_MASK": "IWI_CSR_INTR_MASK",
    "IWI_CSR_INDIRECT_ADDR": "IWI_CSR_INDIRECT_ADDR",
    "IWI_CSR_INDIRECT_DATA": "IWI_CSR_INDIRECT_DATA",
    "IWI_CSR_AUTOINC_ADDR": "IWI_CSR_AUTOINC_ADDR",
    "IWI_CSR_AUTOINC_DATA": "IWI_CSR_AUTOINC_DATA",
    "IWI_CSR_RST": "IWI_CSR_RST",
    "IWI_CSR_CTL": "IWI_CSR_CTL",
    "IWI_CSR_IO": "IWI_CSR_IO",
    "IWI_CSR_CMD_BASE": "IWI_CSR_CMD_BASE",
    "IWI_CSR_CMD_SIZE": "IWI_CSR_CMD_SIZE",
    "IWI_CSR_CMD_RIDX": "IWI_CSR_CMD_RIDX",
    "IWI_CSR_CMD_WIDX": "IWI_CSR_CMD_WIDX",
    "IWI_CSR_TX1_BASE": "IWI_CSR_TX1_BASE",
    "IWI_CSR_TX1_SIZE": "IWI_CSR_TX1_SIZE",
    "IWI_CSR_TX2_BASE": "IWI_CSR_TX2_BASE",
    "IWI_CSR_TX2_SIZE": "IWI_CSR_TX2_SIZE",
    "IWI_CSR_TX3_BASE": "IWI_CSR_TX3_BASE",
    "IWI_CSR_TX3_SIZE": "IWI_CSR_TX3_SIZE",
    "IWI_CSR_TX4_BASE": "IWI_CSR_TX4_BASE",
    "IWI_CSR_TX4_SIZE": "IWI_CSR_TX4_SIZE",
    "IWI_CSR_TX1_RIDX": "IWI_CSR_TX1_RIDX",
    "IWI_CSR_TX2_RIDX": "IWI_CSR_TX2_RIDX",
    "IWI_CSR_TX3_RIDX": "IWI_CSR_TX3_RIDX",
    "IWI_CSR_TX4_RIDX": "IWI_CSR_TX4_RIDX",
    "IWI_CSR_TX1_WIDX": "IWI_CSR_TX1_WIDX",
    "IWI_CSR_TX2_WIDX": "IWI_CSR_TX2_WIDX",
    "IWI_CSR_TX3_WIDX": "IWI_CSR_TX3_WIDX",
    "IWI_CSR_TX4_WIDX": "IWI_CSR_TX4_WIDX",
    "IWI_CSR_RX_BASE": "IWI_CSR_RX_BASE",
    "IWI_CSR_RX_RIDX": "IWI_CSR_RX_RIDX",
    "IWI_CSR_RX_WIDX": "IWI_CSR_RX_WIDX",
    "IWI_CSR_TABLE0_SIZE": "IWI_CSR_TABLE0_SIZE",
    "IWI_CSR_TABLE0_BASE": "IWI_CSR_TABLE0_BASE",
    "IWI_CSR_NODE_BASE": "IWI_CSR_NODE_BASE",
    "IWI_CSR_READ_INT": "IWI_CSR_READ_INT",
    "IWI_CSR_CURRENT_TX_RATE": "IWI_CSR_CURRENT_TX_RATE",
    "IWI_INTR_RX_DONE": "IWI_INTR_RX_DONE",
    "IWI_INTR_CMD_DONE": "IWI_INTR_CMD_DONE",
    "IWI_INTR_TX1_DONE": "IWI_INTR_TX1_DONE",
    "IWI_INTR_TX2_DONE": "IWI_INTR_TX2_DONE",
    "IWI_INTR_TX3_DONE": "IWI_INTR_TX3_DONE",
    "IWI_INTR_TX4_DONE": "IWI_INTR_TX4_DONE",
    "IWI_INTR_FW_INITED": "IWI_INTR_FW_INITED",
    "IWI_INTR_RADIO_OFF": "IWI_INTR_RADIO_OFF",
    "IWI_INTR_FATAL_ERROR": "IWI_INTR_FATAL_ERROR",
    "IWI_INTR_PARITY_ERROR": "IWI_INTR_PARITY_ERROR",
    "IWI_INTR_MASK": "IWI_INTR_MASK",
    "IWI_RST_PRINCETON_RESET": "IWI_RST_PRINCETON_RESET",
    "IWI_RST_STANDBY": "IWI_RST_STANDBY",
    "IWI_RST_LED_ACTIVITY": "IWI_RST_LED_ACTIVITY",
    "IWI_RST_LED_ASSOCIATED": "IWI_RST_LED_ASSOCIATED",
    "IWI_RST_LED_OFDM": "IWI_RST_LED_OFDM",
    "IWI_RST_SOFT_RESET": "IWI_RST_SOFT_RESET",
    "IWI_RST_MASTER_DISABLED": "IWI_RST_MASTER_DISABLED",
    "IWI_RST_STOP_MASTER": "IWI_RST_STOP_MASTER",
    "IWI_RST_GATE_ODMA": "IWI_RST_GATE_ODMA",
    "IWI_RST_GATE_IDMA": "IWI_RST_GATE_IDMA",
    "IWI_RST_GATE_ADMA": "IWI_RST_GATE_ADMA",
    "IWI_CTL_CLOCK_READY": "IWI_CTL_CLOCK_READY",
    "IWI_CTL_ALLOW_STANDBY": "IWI_CTL_ALLOW_STANDBY",
    "IWI_CTL_INIT": "IWI_CTL_INIT",
    "IWI_IO_RADIO_ENABLED": "IWI_IO_RADIO_ENABLED",
    "IWI_READ_INT_INIT_HOST": "IWI_READ_INT_INIT_HOST",
    "IWI_CB_DEFAULT_CTL": "IWI_CB_DEFAULT_CTL",
    "IWI_CB_MAXDATALEN": "IWI_CB_MAXDATALEN",
    "IWI_CMD_RING_COUNT": "IWI_CMD_RING_COUNT",
    "IWI_TX_RING_COUNT": "IWI_TX_RING_COUNT",
    "IWI_RX_RING_COUNT": "IWI_RX_RING_COUNT",
    "IWI_MAX_NSEG": "IWI_MAX_NSEG",
    "IWI_HDR_TYPE_DATA": "IWI_HDR_TYPE_DATA",
    "IWI_HDR_TYPE_COMMAND": "IWI_HDR_TYPE_COMMAND",
    "IWI_HDR_TYPE_NOTIF": "IWI_HDR_TYPE_NOTIF",
    "IWI_HDR_TYPE_FRAME": "IWI_HDR_TYPE_FRAME",
    "IWI_HDR_FLAG_IRQ": "IWI_HDR_FLAG_IRQ",
    "IWI_DATA_CMD_TX": "IWI_DATA_CMD_TX",
    "IWI_DATA_FLAG_SHPREAMBLE": "IWI_DATA_FLAG_SHPREAMBLE",
    "IWI_DATA_FLAG_NO_WEP": "IWI_DATA_FLAG_NO_WEP",
    "IWI_DATA_FLAG_NEED_ACK": "IWI_DATA_FLAG_NEED_ACK",
    "IWI_DATA_XFLAG_QOS": "IWI_DATA_XFLAG_QOS",
    "IWI_CMD_ENABLE": "IWI_CMD_ENABLE",
    "IWI_CMD_SET_CONFIG": "IWI_CMD_SET_CONFIG",
    "IWI_CMD_SET_ESSID": "IWI_CMD_SET_ESSID",
    "IWI_CMD_SET_MAC_ADDRESS": "IWI_CMD_SET_MAC_ADDRESS",
    "IWI_CMD_SET_RTS_THRESHOLD": "IWI_CMD_SET_RTS_THRESHOLD",
    "IWI_CMD_SET_FRAG_THRESHOLD": "IWI_CMD_SET_FRAG_THRESHOLD",
    "IWI_CMD_SET_POWER_MODE": "IWI_CMD_SET_POWER_MODE",
    "IWI_CMD_SET_WEP_KEY": "IWI_CMD_SET_WEP_KEY",
    "IWI_CMD_SCAN": "IWI_CMD_SCAN",
    "IWI_CMD_ASSOCIATE": "IWI_CMD_ASSOCIATE",
    "IWI_CMD_SET_RATES": "IWI_CMD_SET_RATES",
    "IWI_CMD_ABORT_SCAN": "IWI_CMD_ABORT_SCAN",
    "IWI_CMD_SET_WME_PARAMS": "IWI_CMD_SET_WME_PARAMS",
    "IWI_CMD_SCAN_EXT": "IWI_CMD_SCAN_EXT",
    "IWI_CMD_SET_OPTIE": "IWI_CMD_SET_OPTIE",
    "IWI_CMD_DISABLE": "IWI_CMD_DISABLE",
    "IWI_CMD_SET_IV": "IWI_CMD_SET_IV",
    "IWI_CMD_SET_TX_POWER": "IWI_CMD_SET_TX_POWER",
    "IWI_CMD_SET_SENSITIVITY": "IWI_CMD_SET_SENSITIVITY",
    "IWI_CMD_SET_WMEIE": "IWI_CMD_SET_WMEIE",
    "IWI_POWER_MODE_CAM": "IWI_POWER_MODE_CAM",
    "IWI_POWER_MODE_PSP": "IWI_POWER_MODE_PSP",
    "IWI_POWER_MODE_MAX": "IWI_POWER_MODE_MAX",
    "IWI_MODE_11A": "IWI_MODE_11A",
    "IWI_MODE_11B": "IWI_MODE_11B",
    "IWI_MODE_11G": "IWI_MODE_11G",
    "IWI_AUTH_OPEN": "IWI_AUTH_OPEN",
    "IWI_AUTH_SHARED": "IWI_AUTH_SHARED",
    "IWI_AUTH_NONE": "IWI_AUTH_NONE",
    "IWI_HC_ASSOC": "IWI_HC_ASSOC",
    "IWI_HC_REASSOC": "IWI_HC_REASSOC",
    "IWI_HC_DISASSOC": "IWI_HC_DISASSOC",
    "IWI_HC_IBSS_START": "IWI_HC_IBSS_START",
    "IWI_HC_IBSS_RECONF": "IWI_HC_IBSS_RECONF",
    "IWI_HC_DISASSOC_QUIET": "IWI_HC_DISASSOC_QUIET",
    "IWI_POLICY_WME": "IWI_POLICY_WME",
    "IWI_POLICY_WPA": "IWI_POLICY_WPA",
    "IWI_ANTENNA_AUTO": "IWI_ANTENNA_AUTO",
    "IWI_ANTENNA_A": "IWI_ANTENNA_A",
    "IWI_ANTENNA_SLOWDIV": "IWI_ANTENNA_SLOWDIV",
    "IWI_ANTENNA_B": "IWI_ANTENNA_B",
    "IWI_RATESET_TYPE_NEGOTIATED": "IWI_RATESET_TYPE_NEGOTIATED",
    "IWI_RATESET_TYPE_SUPPORTED": "IWI_RATESET_TYPE_SUPPORTED",
    "IWI_RATESET_SIZE": "IWI_RATESET_SIZE",
    "IWI_TXPOWER_MAX": "IWI_TXPOWER_MAX",
    "IWI_SCAN_CHANNELS": "IWI_SCAN_CHANNELS",
    "IWI_CHAN_5GHZ": "IWI_CHAN_5GHZ",
    "IWI_CHAN_2GHZ": "IWI_CHAN_2GHZ",
    "IWI_SCAN_TYPE_PASSIVE_STOP": "IWI_SCAN_TYPE_PASSIVE_STOP",
    "IWI_SCAN_TYPE_PASSIVE": "IWI_SCAN_TYPE_PASSIVE",
    "IWI_SCAN_TYPE_DIRECTED": "IWI_SCAN_TYPE_DIRECTED",
    "IWI_SCAN_TYPE_BROADCAST": "IWI_SCAN_TYPE_BROADCAST",
    "IWI_SCAN_TYPE_BDIRECTED": "IWI_SCAN_TYPE_BDIRECTED",
    "IWI_SCAN_TYPES": "IWI_SCAN_TYPES",
    "IWI_WEP_KEY_CMD_SETKEY": "IWI_WEP_KEY_CMD_SETKEY",
    "IWI_RSSI_TO_DBM": "IWI_RSSI_TO_DBM",
    "IWI_MEM_EEPROM_EVENT": "IWI_MEM_EEPROM_EVENT",
    "IWI_MEM_EEPROM_CTL": "IWI_MEM_EEPROM_CTL",
    "IWI_EEPROM_MAC": "IWI_EEPROM_MAC",
    "IWI_EEPROM_NIC": "IWI_EEPROM_NIC",
    "IWI_EEPROM_SKU": "IWI_EEPROM_SKU",
    "IWI_EEPROM_DELAY": "IWI_EEPROM_DELAY",
    "IWI_EEPROM_C": "IWI_EEPROM_C",
    "IWI_EEPROM_S": "IWI_EEPROM_S",
    "IWI_EEPROM_D": "IWI_EEPROM_D",
    "IWI_EEPROM_Q": "IWI_EEPROM_Q",
    "IWI_EEPROM_SHIFT_D": "IWI_EEPROM_SHIFT_D",
    "IWI_EEPROM_SHIFT_Q": "IWI_EEPROM_SHIFT_Q",
}

# Our name -> (kind, struct, member).  Kind is "sizeof", "offsetof" or
# "arraylen"; arrays use their element count.  Computed from the packed
# struct definitions in if_iwireg.h.
LAYOUT = {
    "IWI_TX_DESC_SIZE": ("sizeof", "iwi_tx_desc"),
    "IWI_CMD_DESC_SIZE": ("sizeof", "iwi_cmd_desc"),
    "IWI_CMD_DESC_DATA_MAX": ("arraylen", "iwi_cmd_desc", "data"),
    "IWI_HDR_SIZE": ("sizeof", "iwi_hdr"),
    "IWI_RX_FRAME_HDR_SIZE": ("sizeof", "iwi_frame"),
    "IWI_RX_FRAME_OFF_LEN": ("offsetof", "iwi_frame", "len"),
    "IWI_TX_DESC_OFF_HDR": ("offsetof", "iwi_tx_desc", "hdr"),
    "IWI_TX_DESC_OFF_STATION": ("offsetof", "iwi_tx_desc", "station"),
    "IWI_TX_DESC_OFF_CMD": ("offsetof", "iwi_tx_desc", "cmd"),
    "IWI_TX_DESC_OFF_SEQ": ("offsetof", "iwi_tx_desc", "seq"),
    "IWI_TX_DESC_OFF_LEN": ("offsetof", "iwi_tx_desc", "len"),
    "IWI_TX_DESC_OFF_PRIORITY": ("offsetof", "iwi_tx_desc", "priority"),
    "IWI_TX_DESC_OFF_FLAGS": ("offsetof", "iwi_tx_desc", "flags"),
    "IWI_TX_DESC_OFF_XFLAGS": ("offsetof", "iwi_tx_desc", "xflags"),
    "IWI_TX_DESC_OFF_WEP_TXKEY": ("offsetof", "iwi_tx_desc", "wep_txkey"),
    "IWI_TX_DESC_OFF_WEPKEY": ("offsetof", "iwi_tx_desc", "wepkey"),
    "IWI_TX_DESC_OFF_RATE": ("offsetof", "iwi_tx_desc", "rate"),
    "IWI_TX_DESC_OFF_ANTENNA": ("offsetof", "iwi_tx_desc", "antenna"),
    "IWI_TX_DESC_OFF_WH": ("offsetof", "iwi_tx_desc", "wh"),
    "IWI_TX_DESC_OFF_IV": ("offsetof", "iwi_tx_desc", "iv"),
    "IWI_TX_DESC_OFF_EIV": ("offsetof", "iwi_tx_desc", "eiv"),
    "IWI_TX_DESC_OFF_NSEG": ("offsetof", "iwi_tx_desc", "nseg"),
    "IWI_TX_DESC_OFF_SEG_ADDR": ("offsetof", "iwi_tx_desc", "seg_addr"),
    "IWI_TX_DESC_OFF_SEG_LEN": ("offsetof", "iwi_tx_desc", "seg_len"),
}

# Values that exist only as code in if_iwi.c, not as #defines.
ALLOWLIST = {
    "IWI_RX_RING_SLOT_STRIDE": (
        4, "if_iwi.c: data->reg = IWI_CSR_RX_BASE + i * 4"),
    "IWI_RING_DMA_ALIGN": (
        4, "if_iwi.c: bus_dma_tag_create(..., 4, 0, ...)"),
}

# Facts from FreeBSD net80211 needed to lay out struct iwi_tx_desc.
# ieee80211_crypto.h: #define IEEE80211_KEYBUF_128_SIZE 16
# ieee80211.h: struct ieee80211_qosframe_addr4 is 32 bytes (__packed),
#   i.e. 2+2+6+6+6+2+6+2.  Both URLs are listed in docs/reference/NOTES.md.
EXTERNAL_CONSTS = {"IEEE80211_KEYBUF_128_SIZE": 16}
EXTERNAL_STRUCT_SIZES = {"ieee80211_qosframe_addr4": 32}

TYPE_SIZES = {
    "uint8_t": 1, "int8_t": 1,
    "uint16_t": 2, "int16_t": 2,
    "uint32_t": 4, "int32_t": 4,
    "uint64_t": 8, "int64_t": 8,
}

STRUCT_RE = re.compile(r"struct\s+(\w+)\s*\{(.*?)\}\s*(__packed\s*)?;", re.S)
MEMBER_RE = re.compile(
    r"^\s*(struct\s+\w+|u?int(?:8|16|32|64)_t)\s+([A-Za-z_]\w*)"
    r"\s*(?:\[\s*([^\]]+?)\s*\])?\s*$")

TOKEN_RE = re.compile(
    r"\s*(?:(?P<num>0[xX][0-9a-fA-F]+|\d+)[uUlL]*|"
    r"(?P<id>[A-Za-z_]\w*)|"
    r"(?P<op><<|>>|[-+*/%&|^~()]))")


class VerifyError(Exception):
    pass


def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    return re.sub(r"//[^\n]*", " ", text)


def parse_defines(path):
    with open(path, "r", encoding="utf-8") as fh:
        text = strip_comments(fh.read())
    text = text.replace("\\\n", " ")      # join continuations
    defines = {}
    for line in text.splitlines():
        m = re.match(r"\s*#\s*define\s+([A-Za-z_]\w*)\s+(\S.*?)\s*$", line)
        if m:
            defines[m.group(1)] = m.group(2)
    return defines, text


def parse_structs(text):
    """Parse simple packed structs: scalar/struct members and 1-D arrays."""
    structs = {}
    for m in STRUCT_RE.finditer(text):
        name, body, packed = m.group(1), m.group(2), bool(m.group(3))
        # Drop preprocessor lines that document field values in-place.
        body = "\n".join(ln for ln in body.splitlines()
                         if not ln.strip().startswith("#"))
        members = []
        ok = True
        for chunk in body.split(";"):
            chunk = chunk.strip()
            if not chunk:
                continue
            mm = MEMBER_RE.match(chunk)
            if not mm:
                ok = False
                break
            members.append((mm.group(1), mm.group(2), mm.group(3)))
        if ok:
            structs[name] = (packed, members)
    return structs


def tokenize(text):
    tokens = []
    pos = 0
    while pos < len(text):
        m = TOKEN_RE.match(text, pos)
        if not m:
            if text[pos:].strip() == "":
                break
            raise VerifyError("cannot parse %r near %r" % (text, text[pos:]))
        pos = m.end()
        if m.group("num") is not None:
            lit = m.group("num")
            tokens.append(("num", int(lit, 16) if lit[:2].lower() == "0x"
                           else int(lit, 10)))
        elif m.group("id") is not None:
            tokens.append(("id", m.group("id")))
        else:
            tokens.append(("op", m.group("op")))
    if not tokens:
        raise VerifyError("empty expression %r" % (text,))
    return tokens


class Parser(object):
    def __init__(self, tokens, resolve):
        self.tokens = tokens
        self.pos = 0
        self.resolve = resolve

    def peek(self):
        if self.pos < len(self.tokens):
            return self.tokens[self.pos]
        return (None, None)

    def take(self):
        tok = self.peek()
        self.pos += 1
        return tok

    def parse(self):
        value = self.binary(0)
        if self.pos != len(self.tokens):
            raise VerifyError("trailing tokens in expression")
        return value

    # Precedence levels, lowest first.
    LEVELS = [
        ("|",), ("^",), ("&",), ("<<", ">>"), ("+", "-"), ("*", "/", "%"),
    ]

    def binary(self, level):
        if level == len(self.LEVELS):
            return self.unary()
        value = self.binary(level + 1)
        while True:
            kind, op = self.peek()
            if kind != "op" or op not in self.LEVELS[level]:
                return value
            self.take()
            rhs = self.binary(level + 1)
            if op == "|":
                value |= rhs
            elif op == "^":
                value ^= rhs
            elif op == "&":
                value &= rhs
            elif op == "<<":
                value <<= rhs
            elif op == ">>":
                value >>= rhs
            elif op == "+":
                value += rhs
            elif op == "-":
                value -= rhs
            elif op == "*":
                value *= rhs
            else:
                if rhs == 0:
                    raise VerifyError("division by zero")
                value = value // rhs if op == "/" else value % rhs

    def unary(self):
        kind, tok = self.peek()
        if kind == "op" and tok == "~":
            self.take()
            return ~self.unary()
        if kind == "op" and tok == "-":
            self.take()
            return -self.unary()
        if kind == "op" and tok == "+":
            self.take()
            return self.unary()
        if kind == "op" and tok == "(":
            self.take()
            value = self.binary(0)
            kind, tok = self.take()
            if (kind, tok) != ("op", ")"):
                raise VerifyError("missing ')' in expression")
            return value
        if kind == "num":
            self.take()
            return tok
        if kind == "id":
            self.take()
            return self.resolve(tok)
        raise VerifyError("unexpected token %r" % (tok,))


def evaluate(text, resolve):
    return Parser(tokenize(text), resolve).parse()


def compute_struct(name, structs, eval_ref, cache):
    """Return (size, member_offsets, member_array_lengths)."""
    if name in cache:
        return cache[name]
    if name in EXTERNAL_STRUCT_SIZES:
        result = (EXTERNAL_STRUCT_SIZES[name], {}, {})
        cache[name] = result
        return result
    if name not in structs:
        raise VerifyError("struct %s not found in reference" % name)
    packed, members = structs[name]
    offset = 0
    offsets = {}
    lengths = {}
    max_align = 1
    for typ, member, count_expr in members:
        if typ.startswith("struct "):
            sub = typ.split(None, 1)[1]
            size = compute_struct(sub, structs, eval_ref, cache)[0]
            align = 1 if packed else min(size, 8)
        else:
            size = TYPE_SIZES[typ]
            align = size
        max_align = max(max_align, align)
        if not packed:
            offset = (offset + align - 1) // align * align
        offsets[member] = offset
        count = 1 if count_expr is None else eval_ref(count_expr)
        lengths[member] = count
        offset += size * count
    if not packed:
        offset = (offset + max_align - 1) // max_align * max_align
    result = (offset, offsets, lengths)
    cache[name] = result
    return result


def make_ref_evaluator(defines, structs):
    cache = {}
    resolving = set()
    struct_cache = {}

    def eval_ref(text):
        return evaluate(text, resolve)

    def resolve(name):
        if name in EXTERNAL_CONSTS:
            return EXTERNAL_CONSTS[name]
        if name not in defines:
            raise VerifyError("identifier %r is not defined in the reference"
                              % name)
        if name in cache:
            return cache[name]
        if name in resolving:
            raise VerifyError("recursive definition of %r" % name)
        resolving.add(name)
        raw = defines[name].strip()
        m = re.match(r"^\(?\s*sizeof\s*\(\s*struct\s+(\w+)\s*\)\s*\)?$", raw)
        if m:
            value = compute_struct(m.group(1), structs, eval_ref,
                                   struct_cache)[0]
        else:
            value = evaluate(raw, resolve)
        resolving.discard(name)
        cache[name] = value
        return value

    return resolve


def make_header_evaluator(defines):
    cache = {}
    resolving = set()

    def resolve(name):
        if name not in defines:
            raise VerifyError("identifier %r is not defined in the header"
                              % name)
        if name in cache:
            return cache[name]
        if name in resolving:
            raise VerifyError("recursive definition of %r" % name)
        resolving.add(name)
        value = evaluate(defines[name], resolve)
        resolving.discard(name)
        cache[name] = value
        return value

    return resolve


def main():
    try:
        ours, _ = parse_defines(HEADER)
        ref, ref_text = parse_defines(REFERENCE)
    except (IOError, OSError) as exc:
        print("ERROR: %s" % exc, file=sys.stderr)
        return 1

    structs = parse_structs(ref_text)
    ref_value = make_ref_evaluator(ref, structs)
    ref_expr = lambda expr: evaluate(expr, ref_value)
    our_value = make_header_evaluator(ours)

    problems = []
    layout_cache = {}

    for name in sorted(ours):
        if not name.startswith("IWI_"):
            problems.append("%s: constant does not use the IWI_ prefix" % name)

    # Tables must not overlap and must cover exactly the header's constants.
    overlap = (set(MAPPING) & set(LAYOUT)) | (set(MAPPING) & set(ALLOWLIST)) \
        | (set(LAYOUT) & set(ALLOWLIST))
    for name in sorted(overlap):
        problems.append("%s: listed in more than one table" % name)
    for name in sorted(set(MAPPING) | set(LAYOUT) | set(ALLOWLIST)):
        if name not in ours:
            problems.append("%s: table entry has no #define in the header"
                            % name)
    for name in sorted(set(ours) - set(MAPPING) - set(LAYOUT) - set(ALLOWLIST)):
        problems.append("%s: no reference mapping for this constant" % name)

    verified = 0
    allow_ok = 0
    for name in sorted(ours):
        try:
            actual = our_value(name)
        except VerifyError as exc:
            problems.append("%s: cannot evaluate header value (%s)"
                            % (name, exc))
            continue

        try:
            if name in LAYOUT:
                kind = LAYOUT[name][0]
                struct = LAYOUT[name][1]
                size, offsets, lengths = compute_struct(
                    struct, structs, ref_expr, layout_cache)
                if kind == "sizeof":
                    expected = size
                    origin = "sizeof(struct %s)" % struct
                elif kind == "offsetof":
                    member = LAYOUT[name][2]
                    if member not in offsets:
                        raise VerifyError("no member %r in struct %s"
                                          % (member, struct))
                    expected = offsets[member]
                    origin = "offsetof(struct %s, %s)" % (struct, member)
                else:
                    member = LAYOUT[name][2]
                    if member not in lengths:
                        raise VerifyError("no member %r in struct %s"
                                          % (member, struct))
                    expected = lengths[member]
                    origin = "array length of struct %s.%s" % (struct, member)
                ref_name = None
            elif name in ALLOWLIST:
                expected, origin = ALLOWLIST[name]
                ref_name = None
            else:
                ref_name = MAPPING[name]
                if ref_name not in ref:
                    raise VerifyError("#define %s not found in the reference"
                                      % ref_name)
                expected = ref_value(ref_name)
                origin = "#define %s" % ref_name
        except VerifyError as exc:
            problems.append("%s: %s" % (name, exc))
            continue

        if actual != expected:
            problems.append(
                "%s: value 0x%x != 0x%x (%s)" % (name, actual, expected, origin))
        elif name in ALLOWLIST:
            allow_ok += 1
        else:
            verified += 1

    for name in sorted(ALLOWLIST):
        if name not in ours:
            problems.append("%s: allowlist entry missing from header" % name)

    print("header:    %s" % os.path.relpath(HEADER, ROOT))
    print("reference: %s" % os.path.relpath(REFERENCE, ROOT))
    for problem in problems:
        print("MISMATCH: %s" % problem, file=sys.stderr)
    print("%d constants verified, %d mismatch(es)" % (verified, len(problems)))
    failed = len(ours) - verified - allow_ok
    summary = ("%d constants total: %d verified against iwi(4) defines/layout"
               " + %d allowlisted from if_iwi.c"
               % (len(ours), verified, allow_ok))
    if failed:
        summary += ", %d not verified" % failed
    print(summary)
    print("allowlisted: %s" % ", ".join(sorted(ALLOWLIST)))
    return 0 if not problems else 1


if __name__ == "__main__":
    sys.exit(main())
