# @dottalk.file v1
# subsystem: tools
# layer: tool
# owns: vCard in and out for x64 tables (CARD + CARDPROP) through engine commands, with publish-after-verify
# project: project.x64base.runtime
# lane: data_formats
# owner: member.derald
# status: candidate
# entry: python -m tools.xfmt vcard-in | vcard-out
# invoked_by: manual; tools/xfmt/test_xfmt_vcard.py
"""vCard <-> x64 tables, milestone M5 of the data formats lane (AIF-206).

THE ENGINE DOES THE WORK (owner card "Approve all as recommended", rulings
V-a..V-h, 2026-12-16 PT). The engine's vCard commands (steps V1 and V2):

    create + load   DDL CREATE DBF X64 <stage>/<T>.dbf FROM <card schema>
                        SEED VCARD <src> EMIT SIDECARS
                    DDL CREATE DBF X64 <stage>/<T>PROP.dbf FROM <prop schema>
                        SEED VCARDPROP <src> EMIT SIDECARS
    read back       EXPORT TO <file> NDJSON   (block reads, memo text)
    write out       EXPORT TO <file> VCARD [VERSION 3.0|4.0]

Two tables (ruling V-a): <T> holds one row per card (CARD_ID, VERSION, UID,
FN, the five N parts, ORG, TITLE, BDAY); <T>PROP holds every property of
every card, in order (CARD_ID, SEQ, GRP, NAME, PARAMS, VALUE). The schemas
are the shipped templates dottalkpp/data/schemas/vcard_card.schema.json and
vcard_prop.schema.json, with the table names set.

Python adds staging, publish-after-verify for BOTH tables or NEITHER (F-i),
and the oracle: an independent vCard reader written here from RFC 6350,
RFC 2426, the vCard 2.1 specification and RFC 6868, using Python's own
codecs (cp1252, latin-1, base64), under the vCard equivalence rule v1
(README.md).
"""
from __future__ import annotations

import base64
import binascii
import json
import re
import shutil
from decimal import Decimal
from pathlib import Path

from . import engine
from .csvfmt import (MISMATCH_LIMIT, TABLE_NAME_MAX, ConvertError, Result, _check_table_name,
                     _drop_staging, _existing, _fields_from_schema_doc, _new_staging, _sha256,
                     _stamp, _write_schema)
from .engine import EngineError
from .jsonfmt import _oracle_records

SCHEMA_DIR = engine.DATA_ROOT / "schemas"
CARD_TEMPLATE = SCHEMA_DIR / "vcard_card.schema.json"
PROP_TEMPLATE = SCHEMA_DIR / "vcard_prop.schema.json"
PROP_SUFFIX = "PROP"

# Properties whose value keeps its escapes (V-c): structured and list values.
STRUCTURED = {"N", "ADR", "ORG", "GENDER", "CLIENTPIDMAP", "CATEGORIES", "NICKNAME",
              "REQUEST-STATUS"}
_TOKEN = re.compile(r"^[A-Za-z0-9-]+$")
_BARE_ENCODINGS = {"QUOTED-PRINTABLE", "BASE64", "8BIT", "7BIT", "B"}


class VcardError(ValueError):
    """The independent reader refuses the file."""


# ------------------------------------------------ the independent reader

def _split_unquoted(s: str, sep: str) -> list[str]:
    out, cur, quoted = [], [], False
    for ch in s:
        if ch == '"':
            quoted = not quoted
        if ch == sep and not quoted:
            out.append("".join(cur))
            cur = []
        else:
            cur.append(ch)
    out.append("".join(cur))
    return out


def _colon(s: str) -> int:
    quoted = False
    for i, ch in enumerate(s):
        if ch == '"':
            quoted = not quoted
        elif ch == ":" and not quoted:
            return i
    return -1


def _caret(v: str) -> str:
    """RFC 6868: ^n -> LF, ^^ -> ^, ^' -> a double quote; other ^ kept."""
    return re.sub(r"\^([nN^'])", lambda m: {"^": "^", "'": '"'}.get(m.group(1), "\n"), v)


def _unescape(v: str, structured: bool) -> str:
    """V-c: text loses its escapes; structured values keep them, except \\n."""
    def one(m: re.Match) -> str:
        c = m.group(1)
        if c in "nN":
            return "\n"
        if not structured and c in "\\,;:":
            return c
        return m.group(0)
    return re.sub(r"\\(.)", one, v, flags=re.S)


def _qp(raw: bytes) -> bytes:
    out = bytearray()
    i = 0
    while i < len(raw):
        if raw[i:i + 1] != b"=":
            out += raw[i:i + 1]
            i += 1
            continue
        pair = raw[i + 1:i + 3]
        if len(pair) < 2 or not re.fullmatch(rb"[0-9A-Fa-f]{2}", pair):
            raise VcardError("a bad QUOTED-PRINTABLE sequence")
        out.append(int(pair, 16))
        i += 3
    return bytes(out)


def _decode(raw: bytes, charset: str) -> str:
    cs = charset.upper()
    codec = {"": "utf-8", "UTF-8": "utf-8", "UTF8": "utf-8", "US-ASCII": "utf-8", "ASCII": "utf-8",
             "ISO-8859-1": "latin-1", "LATIN1": "latin-1", "ISO8859-1": "latin-1",
             "WINDOWS-1252": "cp1252", "CP1252": "cp1252"}.get(cs)
    if codec is None:
        raise VcardError(f"CHARSET={charset} is not read")
    try:
        return raw.decode(codec, errors="strict")
    except UnicodeDecodeError as exc:
        raise VcardError(f"the value is not {charset or 'UTF-8'}: {exc}") from None


def _b64(raw: bytes) -> str:
    text = re.sub(rb"[ \t\r\n]", b"", raw)
    try:
        base64.b64decode(text, validate=True)
    except (binascii.Error, ValueError) as exc:
        raise VcardError(f"a bad base64 value: {exc}") from None
    if len(text) % 4:
        raise VcardError("a bad base64 value (length)")
    return text.decode("ascii")


def _logical_lines(data: bytes) -> list[bytes]:
    if data.startswith(b"\xef\xbb\xbf"):
        data = data[3:]
    phys = [ln[:-1] if ln.endswith(b"\r") else ln for ln in data.split(b"\n")]
    if phys and phys[-1] == b"":
        phys.pop()
    out: list[bytes] = []
    i = 0
    while i < len(phys):
        cur = phys[i]
        i += 1
        while True:
            c = _colon(cur.decode("latin-1"))
            head = cur[:c].decode("latin-1").upper() if c >= 0 else ""
            qp = c >= 0 and any(p in ("QUOTED-PRINTABLE", "ENCODING=QUOTED-PRINTABLE")
                                for p in _split_unquoted(head, ";")[1:])
            if qp and cur.endswith(b"=") and i < len(phys):      # 2.1 soft line break
                cur = cur[:-1] + phys[i]
                i += 1
            elif i < len(phys) and phys[i][:1] in (b" ", b"\t"):  # RFC folding
                cur += phys[i][1:]
                i += 1
            else:
                break
        out.append(cur)
    return out


def read_vcards(path: Path) -> list[dict]:
    """Cards as dicts {version, props: [{group, name, params: [(NAME, [values])], value}]}.
    Raises VcardError for what the rulings refuse."""
    lines = _logical_lines(Path(path).read_bytes())
    cards: list[dict] = []
    body: list[bytes] | None = None
    for ln in lines:
        s = ln.decode("latin-1")
        c = _colon(s)
        blank = s.strip(" \t") == ""
        is_begin = c >= 0 and s[:c].upper() == "BEGIN" and s[c + 1:].rstrip(" \t").upper() == "VCARD"
        is_end = c >= 0 and s[:c].upper() == "END" and s[c + 1:].rstrip(" \t").upper() == "VCARD"
        if body is None:
            if blank:
                continue
            if not is_begin:
                raise VcardError("text outside a card")
            body = []
        elif is_begin:
            raise VcardError("a nested BEGIN:VCARD")
        elif is_end:
            cards.append(_card(body))
            body = None
        elif not blank:
            body.append(ln)
    if body is not None:
        raise VcardError("a card has no END:VCARD")
    if not cards:
        raise VcardError("no vCard in the file")
    return cards


def _card(body: list[bytes]) -> dict:
    version = None
    for ln in body:
        s = ln.decode("latin-1")
        c = _colon(s)
        if c < 0:
            raise VcardError("a line with no colon")
        name = _split_unquoted(s[:c], ";")[0].split(".")[-1]
        if name.upper() == "VERSION":
            if version is not None:
                raise VcardError("VERSION appears twice")
            version = s[c + 1:].rstrip(" \t")
            if version not in ("2.1", "3.0", "4.0"):
                raise VcardError(f"VERSION {version} is not read")
    if version is None:
        raise VcardError("a card has no VERSION")
    props = []
    for ln in body:
        s = ln.decode("latin-1")
        c = _colon(s)
        parts = _split_unquoted(s[:c], ";")
        group, name = parts[0].split(".", 1) if "." in parts[0] else ("", parts[0])
        if (group and not _TOKEN.match(group)) or not _TOKEN.match(name):
            raise VcardError(f"bad name {parts[0]!r}")
        name = name.upper()
        if name == "BEGIN":
            raise VcardError("a nested BEGIN")
        params: list[tuple[str, list[str]]] = []

        def add(pn: str, pv: str) -> None:
            for n, vals in params:
                if n == pn:
                    vals.append(pv)
                    return
            params.append((pn, [pv]))

        for part in parts[1:]:
            if not part:
                continue
            if "=" not in part:
                add("ENCODING" if part.upper() in _BARE_ENCODINGS else "TYPE", part)
                continue
            pn, pv = part.split("=", 1)
            if not _TOKEN.match(pn):
                raise VcardError(f"bad parameter name {pn!r}")
            for v in _split_unquoted(pv, ","):
                if len(v) >= 2 and v[0] == '"' and v[-1] == '"':
                    v = v[1:-1]
                add(pn.upper(), _caret(v))
        pmap = dict(params)
        enc = (pmap.get("ENCODING") or [""])[0].upper()
        charset = (pmap.get("CHARSET") or [""])[0]
        if charset and version != "2.1" and charset.upper() not in ("UTF-8", "UTF8"):
            raise VcardError(f"CHARSET={charset} in a {version} card")
        raw = s[c + 1:].encode("latin-1")
        if enc in ("B", "BASE64"):
            value = _b64(raw)
        else:
            if enc == "QUOTED-PRINTABLE":
                raw = _qp(raw)
            if enc in ("QUOTED-PRINTABLE", "8BIT", "7BIT"):
                params = [p for p in params if p[0] != "ENCODING"]
            value = _decode(raw, charset)
            params = [p for p in params if p[0] != "CHARSET"]
            value = _unescape(value, name in STRUCTURED)
        if name == "VERSION":
            value = version
        props.append({"group": group, "name": name, "params": params, "value": value})
    if version != "2.1" and not any(p["name"] == "FN" for p in props):
        raise VcardError(f"a {version} card has no FN")
    return {"version": version, "props": props}


def parse_params(text: str) -> list[tuple[str, list[str]]]:
    """The stored PARAMS text (NAME=v1,v2;NAME2=v) as (NAME, values) pairs."""
    out: list[tuple[str, list[str]]] = []
    if not text.strip():
        return out
    for part in _split_unquoted(text, ";"):
        if not part:
            continue
        pn, _, pv = part.partition("=")
        vals = []
        for v in _split_unquoted(pv, ","):
            if len(v) >= 2 and v[0] == '"' and v[-1] == '"':
                v = v[1:-1]
            vals.append(_caret(v))
        out.append((pn.upper(), vals))
    return out


def _split_struct_slow(v: str) -> list[str]:
    parts, cur, i = [], [], 0
    while i < len(v):
        if v[i] == "\\" and i + 1 < len(v):
            cur.append(v[i:i + 2])
            i += 2
        elif v[i] == ";":
            parts.append("".join(cur))
            cur = []
            i += 1
        else:
            cur.append(v[i])
            i += 1
    parts.append("".join(cur))
    return parts


# --------------------------------------------- the vCard equivalence rule

def _params_key(params) -> dict:
    """Rule 2: names case-insensitive, parameter order ignored, a repeated
    parameter merged into one value list (value order kept); ENCODING values
    compared case-insensitively."""
    out: dict[str, list[str]] = {}
    for n, vals in params:
        out.setdefault(n.upper(), []).extend(v.upper() if n.upper() == "ENCODING" else v
                                             for v in vals)
    return out


def _text(v) -> str:
    return "" if v is None else str(v)


def _num(v) -> int | None:
    try:
        return int(Decimal(str(v)))
    except Exception:  # noqa: BLE001
        return None


def _expected_card_row(n: int, card: dict) -> dict:
    def first(name: str) -> str:
        return next((p["value"] for p in card["props"] if p["name"] == name), "")
    nparts = (_split_struct_slow(first("N")) + [""] * 5)[:5] if first("N") else [""] * 5
    nparts = [_unescape(p, False) for p in nparts]
    org = "; ".join(x for x in (_unescape(p, False) for p in _split_struct_slow(first("ORG"))) if x) \
        if first("ORG") else ""
    return {"CARD_ID": n, "VERSION": card["version"], "UID": first("UID"), "FN": first("FN"),
            "N_FAMILY": nparts[0], "N_GIVEN": nparts[1], "N_ADDITIONAL": nparts[2],
            "N_PREFIX": nparts[3], "N_SUFFIX": nparts[4], "ORG": org,
            "TITLE": first("TITLE"), "BDAY": first("BDAY")}


def _verify_in(cards: list[dict], card_rows: list[dict], prop_rows: list[dict]) -> list[str]:
    problems: list[str] = []
    if len(card_rows) != len(cards):
        problems.append(f"card count: source {len(cards)}, table {len(card_rows)}")
    for n, (card, row) in enumerate(zip(cards, card_rows), start=1):
        want = _expected_card_row(n, card)
        for k, v in want.items():
            got = row.get(k)
            ok = _num(got) == v if k == "CARD_ID" else _text(got) == v.rstrip(" ")
            if not ok:
                problems.append(f"card {n}, field {k}: source {v!r:.60} read back {got!r:.60}")
    want_props = [(n, s, p) for n, card in enumerate(cards, start=1)
                  for s, p in enumerate(card["props"], start=1)]
    if len(prop_rows) != len(want_props):
        problems.append(f"property count: source {len(want_props)}, table {len(prop_rows)}")
    for (n, s, p), row in zip(want_props, prop_rows):
        where = f"card {n}, property {s} ({p['name']})"
        if _num(row.get("CARD_ID")) != n or _num(row.get("SEQ")) != s:
            problems.append(f"{where}: CARD_ID/SEQ read back {row.get('CARD_ID')}/{row.get('SEQ')}")
        if _text(row.get("GRP")) != p["group"] or _text(row.get("NAME")) != p["name"]:
            problems.append(f"{where}: GRP/NAME read back {row.get('GRP')!r}/{row.get('NAME')!r}")
        if _params_key(parse_params(_text(row.get("PARAMS")))) != _params_key(p["params"]):
            problems.append(f"{where}: PARAMS read back {row.get('PARAMS')!r:.60}")
        if _text(row.get("VALUE")) != p["value"]:
            problems.append(f"{where}: VALUE source {p['value']!r:.60} read back "
                            f"{row.get('VALUE')!r:.60}")
        if len(problems) >= MISMATCH_LIMIT:
            problems.append("(stopped after the first mismatches)")
            break
    return problems


# ------------------------------------------------------------- vCard in

def _schema_for(template: Path, table: str, card_table: str) -> dict:
    doc = json.loads(template.read_text(encoding="utf-8"))
    doc["table"] = table
    for rel in doc.get("relations", []):
        rel["parent_table"] = card_table
        rel["child_table"] = table
        rel["name"] = f"{table}_{card_table}"
    return doc


def vcard_in(source: Path, table: str, dest: Path, overwrite: bool = False,
             keep_staging: bool = False) -> Result:
    """Load a .vcf file into <table> (cards) and <table>PROP (properties).
    Both tables are published, or neither."""
    source, dest = Path(source).resolve(), Path(dest).resolve()
    _check_table_name(table)
    prop_table = table + PROP_SUFFIX
    if len(prop_table.encode("utf-8")) > TABLE_NAME_MAX:
        raise ConvertError(f"{prop_table} is over {TABLE_NAME_MAX} bytes")
    if not source.is_file():
        raise ConvertError(f"source not found: {source}")
    dest.mkdir(parents=True, exist_ok=True)
    clash = _existing(dest, table) + _existing(dest, prop_table)
    if clash and not overwrite:
        raise ConvertError(f"{table} or {prop_table} already exists in {dest} "
                           f"({', '.join(p.name for p in clash)}); pass --overwrite to replace them")

    staging = _new_staging(dest / ".xfmt_staging", f"{table}_{_stamp()}_")
    staged_src = staging / "source.vcf"
    shutil.copy2(source, staged_src)
    src_hash = _sha256(staged_src)
    card_doc = _schema_for(CARD_TEMPLATE, table, table)
    prop_doc = _schema_for(PROP_TEMPLATE, prop_table, table)
    card_schema = staging / f"{table}.schema.json"
    prop_schema = staging / f"{prop_table}.schema.json"
    _write_schema(card_schema, card_doc)
    _write_schema(prop_schema, prop_doc)

    seed_src = source if " " not in str(source) else staged_src
    card_dbf, prop_dbf = staging / f"{table}.dbf", staging / f"{prop_table}.dbf"
    card_back, prop_back = staging / "cards.ndjson", staging / "props.ndjson"
    t = engine.run([
        f"DDL CREATE DBF X64 {engine.engine_path(card_dbf)} FROM {engine.engine_path(card_schema)} "
        f"SEED VCARD {engine.engine_path(seed_src)} EMIT SIDECARS",
        f"DDL CREATE DBF X64 {engine.engine_path(prop_dbf)} FROM {engine.engine_path(prop_schema)} "
        f"SEED VCARDPROP {engine.engine_path(seed_src)} EMIT SIDECARS",
        f"USE {engine.engine_path(card_dbf)}",
        f"EXPORT TO {engine.engine_path(card_back)} NDJSON",
        "CLOSE ALL",
        f"USE {engine.engine_path(prop_dbf)}",
        f"EXPORT TO {engine.engine_path(prop_back)} NDJSON",
    ], staging, "load")
    lines = t.text.splitlines()
    refusal = next((" ".join(x.strip() for x in lines[i:i + 2]) for i, ln in enumerate(lines)
                    if "REFUSED" in ln), None)
    if (t.text.count("DDL CREATE DBF: OK") != 2 or t.text.count("Rows imported:") != 2
            or len(re.findall(r"Exported \d+ records", t.text)) != 2):
        raise ConvertError(f"the engine did not load both tables: "
                           f"{refusal or t.tail(6)}\nNothing was published; staging kept at {staging}")
    hashes = re.findall(r"source_sha256 = ([0-9a-f]{64})", t.text)
    if len(hashes) != 2 or any(h != src_hash for h in hashes):
        raise ConvertError(f"the engine recorded source SHA-256 {hashes}, the file checked here "
                           f"is {src_hash}\nNothing was published; staging kept at {staging}")

    try:
        cards = read_vcards(staged_src)
    except VcardError as exc:
        raise ConvertError(f"the engine loaded the file but the independent reader refuses it: "
                           f"{exc}\nNothing was published; staging kept at {staging}") from None
    problems = _verify_in(cards, _oracle_records(card_back, "NDJSON"),
                          _oracle_records(prop_back, "NDJSON"))
    if problems:
        raise ConvertError("the staged tables do not match the source:\n  " + "\n  ".join(problems)
                           + f"\nNothing was published; staging kept at {staging}")

    if clash:
        replaced = staging / "replaced"
        replaced.mkdir()
        for p in clash:
            shutil.move(str(p), str(replaced / p.name))
    for name in (table, prop_table):
        for p in [p for p in staging.iterdir()
                  if p.is_file() and p.name.lower().startswith(name.lower() + ".")
                  and p.name.lower() != f"{name.lower()}.schema.json"]:
            shutil.move(str(p), str(dest / p.name))
    fields = _fields_from_schema_doc(card_doc) + _fields_from_schema_doc(prop_doc)
    result = Result(table, dest / f"{table}.dbf", len(cards), fields, src_hash, staging,
                    notes=[f"{sum(len(c['props']) for c in cards)} propert(ies) into "
                           f"{dest / (prop_table + '.dbf')}"])
    if not keep_staging:
        _drop_staging(staging)
    return result


# ------------------------------------------------------------ vCard out

def _media_type(prop: str, type_value: str) -> str:
    if "/" in type_value:
        return type_value.lower()
    if not type_value:
        return "application/octet-stream"
    return ("audio/" if prop == "SOUND" else "image/") + type_value.lower()


def _expected_out(row: dict, version: str) -> tuple[dict, str]:
    """Rule 4: what EXPORT VCARD must have written for one stored row,
    as (parameter key, value) after the file is read back."""
    name = _text(row.get("NAME")).upper()
    params = parse_params(_text(row.get("PARAMS")))
    value = _text(row.get("VALUE"))
    pmap = _params_key(params)
    enc = (pmap.get("ENCODING") or [""])[0]
    if enc in ("B", "BASE64"):
        media = name in ("PHOTO", "LOGO", "SOUND", "KEY")
        if version == "4.0":
            typ = (dict(params).get("TYPE") or [""])[0]
            pmap.pop("ENCODING", None)
            if media:
                pmap.pop("TYPE", None)
            return pmap, f"data:{_media_type(name, typ)};base64,{value}"
        pmap["ENCODING"] = ["B"]
        return pmap, value
    if version == "3.0" and value.startswith("data:") and "VALUE" not in pmap:
        pmap["VALUE"] = ["uri"]
    return pmap, value.replace("\r\n", "\n").replace("\r", "\n")


def vcard_out(dbf: Path, out: Path, version: str = "4.0", keep_staging: bool = False) -> int:
    """EXPORT ... VCARD into staging, then read the file back with the
    independent reader and check it against the table's own EXPORT NDJSON
    under the vCard equivalence rule before it is moved to `out`. Also checks
    CRLF line ends and lines of at most 75 octets."""
    dbf, out = Path(dbf).resolve(), Path(out).resolve()
    if version not in ("3.0", "4.0"):
        raise ConvertError(f"VERSION must be 3.0 or 4.0, not {version}")
    if not dbf.is_file():
        raise ConvertError(f"table not found: {dbf}")
    out.parent.mkdir(parents=True, exist_ok=True)
    staging = _new_staging(out.parent / ".xfmt_staging", f"out_{dbf.stem}_{_stamp()}_")
    tmp = staging / "export.vcf"
    rows_file = staging / "rows.ndjson"
    t = engine.run([f"USE {engine.engine_path(dbf)}",
                    f"EXPORT TO {engine.engine_path(tmp)} VCARD VERSION {version}",
                    f"EXPORT TO {engine.engine_path(rows_file)} NDJSON"], staging, "export")
    m = re.search(r"Exported (\d+) records to .*\(vCard [0-9.]+, (\d+) card", t.text)
    if not m or not tmp.is_file():
        refusal = next((ln for ln in t.text.splitlines() if "EXPORT" in ln and
                        ("refused" in ln.lower() or "REFUSED" in ln)), t.tail(5))
        raise ConvertError(f"EXPORT ... VCARD refused: {refusal.strip()}\n"
                           f"Nothing was written to {out}; staging kept at {staging}")
    written = int(m.group(1))

    problems: list[str] = []
    data = tmp.read_bytes()
    for i, ln in enumerate(data.split(b"\r\n")[:-1], start=1):
        if len(ln) > 75:
            problems.append(f"line {i} is {len(ln)} octets (over 75)")
        if b"\n" in ln or b"\r" in ln:
            problems.append(f"line {i} has a bare line break (not CRLF)")
    if not data.endswith(b"\r\n"):
        problems.append("the file does not end with CRLF")
    try:
        cards = read_vcards(tmp)
    except VcardError as exc:
        raise ConvertError(f"the independent reader refuses the export: {exc}\n"
                           f"Nothing was written to {out}; staging kept at {staging}") from None

    rows = _oracle_records(rows_file, "NDJSON")
    order = sorted(range(len(rows)), key=lambda i: (_num(rows[i].get("CARD_ID")) or 0,
                                                    _num(rows[i].get("SEQ")) or 0, i))
    by_card: dict[int, list[dict]] = {}
    for i in order:
        r = rows[i]
        if _text(r.get("NAME")).upper() == "VERSION":
            continue
        by_card.setdefault(_num(r.get("CARD_ID")) or 0, []).append(r)
    groups = [by_card[k] for k in sorted(by_card)]
    if len(cards) != len(groups):
        problems.append(f"{len(cards)} card(s) in the file, {len(groups)} in the table")
    if written != sum(len(g) for g in groups):
        problems.append(f"EXPORT said {written} properties, the table has "
                        f"{sum(len(g) for g in groups)} (VERSION rows left out)")
    for c, (card, group) in enumerate(zip(cards, groups), start=1):
        if card["version"] != version:
            problems.append(f"card {c}: VERSION {card['version']}, asked for {version}")
        props = [p for p in card["props"] if p["name"] != "VERSION"]
        if len(props) != len(group):
            problems.append(f"card {c}: {len(props)} properties in the file, {len(group)} rows")
        for s, (p, row) in enumerate(zip(props, group), start=1):
            want_params, want_value = _expected_out(row, version)
            if p["group"] != _text(row.get("GRP")) or p["name"] != _text(row.get("NAME")).upper():
                problems.append(f"card {c}, property {s}: {p['group']}.{p['name']} in the file, "
                                f"row {row.get('GRP')}.{row.get('NAME')}")
            if _params_key(p["params"]) != want_params:
                problems.append(f"card {c}, property {s} ({p['name']}): parameters "
                                f"{_params_key(p['params'])} in the file, {want_params} expected")
            if p["value"] != want_value:
                problems.append(f"card {c}, property {s} ({p['name']}): value {p['value']!r:.60} "
                                f"in the file, {want_value!r:.60} expected")
        if len(problems) >= MISMATCH_LIMIT:
            break
    if problems:
        raise ConvertError("the export does not match the table:\n  " + "\n  ".join(problems)
                           + f"\nNothing was written to {out}; staging kept at {staging}")
    shutil.move(str(tmp), str(out))
    if not keep_staging:
        _drop_staging(staging)
    return len(cards)
