#!/usr/bin/env python3
"""XWP v1 golden frames: build, write and check docs/contracts/X64BASE_XWP_V1_VECTORS.txt.

AIF-196 phase J0. The spec is docs/contracts/X64BASE_XWP_V1.md. Every frame below is
built from the field definitions in that spec (section 4), so the hex in the vectors
file is derived, never hand-typed. The J1 server CTest and the J2 driver JUnit suite
replay these frames; fields listed in MASKED are per-session values a test must mask.

Usage:
    python3 tools/jdbc/xwp_vectors.py --write    regenerate the vectors file
    python3 tools/jdbc/xwp_vectors.py --check    exit 1 if the file is missing or differs
    python3 tools/jdbc/xwp_vectors.py --self-test  decode every frame back and compare

Standard library only; runs on any Python 3.8+.
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
VECTORS = ROOT / "docs" / "contracts" / "X64BASE_XWP_V1_VECTORS.txt"

MAX_FRAME = 16 * 1024 * 1024

# java.sql.Types codes used by XWP v1 (spec section 10.1)
CHAR, VARCHAR, LONGVARCHAR = 1, 12, -1
BIGINT, DECIMAL, INTEGER, DOUBLE = -5, 3, 4, 8
BOOLEAN, DATE, TIMESTAMP_WITH_TIMEZONE, LONGVARBINARY = 16, 91, 2014, -4

TAG_NULL, TAG_VALUE, TAG_LONG = 0, 1, 2
LONG = object()   # a cell whose value follows in LONG_CHUNK frames; never equal to a real value such as 2


# ---- field encoders (spec section 4) ------------------------------------------------

def u8(v: int) -> bytes:
    return struct.pack(">B", v)


def u16(v: int) -> bytes:
    return struct.pack(">H", v)


def u32(v: int) -> bytes:
    return struct.pack(">I", v)


def u64(v: int) -> bytes:
    return struct.pack(">Q", v)


def i32(v: int) -> bytes:
    return struct.pack(">i", v)


def i64(v: int) -> bytes:
    return struct.pack(">q", v)


def f64(v: float) -> bytes:
    return struct.pack(">d", v)


def s(text: str) -> bytes:
    raw = text.encode("utf-8")
    if b"\x00" in raw:
        raise ValueError("NUL not allowed in str")
    return u32(len(raw)) + raw


def b(raw: bytes) -> bytes:
    return u32(len(raw)) + raw


def kv(pairs: list[tuple[str, str]]) -> bytes:
    keys = [k for k, _ in pairs]
    if len(set(keys)) != len(keys) or any(k != k.lower() for k in keys):
        raise ValueError("kv keys must be unique lower case")
    return u16(len(pairs)) + b"".join(s(k) + s(v) for k, v in pairs)


def sqlstate(code: str) -> bytes:
    raw = code.encode("ascii")
    if len(raw) != 5:
        raise ValueError("sqlstate must be 5 bytes")
    return raw


def frame(kind: str, payload: bytes) -> bytes:
    length = 4 + len(payload)
    if length > MAX_FRAME:
        raise ValueError("frame too long")
    return kind.encode("ascii") + u32(length) + payload


def preamble(major: int = 1, minor: int = 0) -> bytes:
    return b"XWP\x00" + u16(major) + u16(minor)


# ---- value encoders by jdbc_type (spec section 10.1) --------------------------------

def canonical_decimal(text: str, scale: int) -> str:
    """Spec 10.4: ['-'] digit+ ['.' digit{scale}], no '+', no exponent, -0 -> 0."""
    t = text.strip()
    neg = t.startswith("-")
    t = t.lstrip("+-")
    whole, _, frac = t.partition(".")
    whole = whole.lstrip("0") or "0"
    frac = (frac + "0" * scale)[:scale]
    out = whole + ("." + frac if scale else "")
    if neg and any(c not in "0." for c in out):
        out = "-" + out
    return out


def cell(jdbc_type: int, value, scale: int = 0) -> bytes:
    if value is None:
        return u8(TAG_NULL)
    if value is LONG:
        return u8(TAG_LONG)
    if jdbc_type in (CHAR, VARCHAR, LONGVARCHAR):
        enc = s(value)
    elif jdbc_type == BIGINT:
        enc = i64(value)
    elif jdbc_type == INTEGER:
        enc = i32(value)
    elif jdbc_type == DOUBLE:
        enc = f64(value)
    elif jdbc_type == DECIMAL:
        enc = s(canonical_decimal(value, scale))
    elif jdbc_type == BOOLEAN:
        enc = u8(1 if value else 0)
    elif jdbc_type == DATE:
        enc = i32(value)              # days since 1970-01-01
    elif jdbc_type == TIMESTAMP_WITH_TIMEZONE:
        enc = i64(value)              # ms since 1970-01-01T00:00:00Z
    elif jdbc_type == LONGVARBINARY:
        enc = b(value)
    else:
        raise ValueError(f"no encoding for jdbc_type {jdbc_type}")
    return u8(TAG_VALUE) + enc


# ---- message builders (spec section 7) ----------------------------------------------

def hello(database: str, options: list[tuple[str, str]]) -> bytes:
    return frame("H", u16(1) + u16(0) + s("x64base-jdbc") + s("0.1.0") + s(database) + kv(options))


def welcome(session_id: int, cancel_key: int, params: list[tuple[str, str]]) -> bytes:
    return frame("w", u16(1) + u16(0) + s("x64base_sqld") + s("0.1.0")
                 + u32(session_id) + u64(cancel_key) + u32(0x00000001) + kv(params))


def auth(member: str, token: str) -> bytes:
    return frame("A", s(member) + s(token))


def auth_ok(member: str, display: str) -> bytes:
    return frame("a", s(member) + s(display))


def ready(state: str = "I") -> bytes:
    return frame("z", state.encode("ascii"))


def query(stmt_id: int, sql: str, fetch_size: int = 0, max_rows: int = 0) -> bytes:
    return frame("Q", u32(stmt_id) + s(sql) + u32(fetch_size) + u32(max_rows))


def row_desc(stmt_id: int, cols: list[dict]) -> bytes:
    body = u32(stmt_id) + u16(len(cols))
    for c in cols:
        body += (s(c["name"]) + s(c["table"]) + c["x64"].encode("ascii") + u32(c["length"])
                 + u16(c["scale"]) + u8(1) + i32(c["jdbc"]) + s(c["type_name"]))
    return frame("d", body)


def rows(stmt_id: int, cols: list[dict], data: list[list]) -> bytes:
    body = u32(stmt_id) + u16(len(data))
    for row in data:
        for c, v in zip(cols, row):
            body += cell(c["jdbc"], v, c["scale"])
    return frame("r", body)


def long_chunk(stmt_id: int, column: int, total: int, last: bool, data: bytes) -> bytes:
    return frame("l", u32(stmt_id) + u16(column) + u64(total) + u8(1 if last else 0) + b(data))


def complete(stmt_id: int, rows_sent: int, more: bool, tag: str = "SELECT") -> bytes:
    return frame("c", u32(stmt_id) + u64(rows_sent) + u8(1 if more else 0) + s(tag))


def fetch(stmt_id: int, count: int) -> bytes:
    return frame("F", u32(stmt_id) + u32(count))


def close(stmt_id: int) -> bytes:
    return frame("C", u32(stmt_id))


def meta(stmt_id: int, kind: int, table_pattern: str, column_pattern: str = "") -> bytes:
    return frame("M", u32(stmt_id) + u8(kind) + s(table_pattern) + s(column_pattern))


def notice(stmt_id: int, state: str, message: str, detail: str = "") -> bytes:
    return frame("n", u32(stmt_id) + sqlstate(state) + s(message) + s(detail))


def error(stmt_id: int, state: str, message: str, detail: str = "", vendor: int = 0) -> bytes:
    return frame("e", u32(stmt_id) + sqlstate(state) + i32(vendor) + s(message) + s(detail))


def ping(nonce: int) -> bytes:
    return frame("P", u32(nonce))


def pong(nonce: int) -> bytes:
    return frame("p", u32(nonce))


def cancel(session_id: int, cancel_key: int) -> bytes:
    return frame("K", u32(session_id) + u64(cancel_key))


def bye() -> bytes:
    return frame("X", b"")


def txn(op: int) -> bytes:
    """XWP 1.2: 1 autocommit on, 2 autocommit off, 3 commit, 4 rollback."""
    return frame("T", u8(op))


# ---- example conversations ----------------------------------------------------------

SESSION_ID = 0x00000101
CANCEL_KEY = 0x0123456789ABCDEF
MASKED = "session_id, cancel_key (WELCOME, CANCEL); server_version (WELCOME)"

COLS = [
    dict(name="ID", table="T_DEMO", x64="I", length=0, scale=0, jdbc=INTEGER, type_name="INTEGER"),
    dict(name="NAME", table="T_DEMO", x64="C", length=20, scale=0, jdbc=CHAR, type_name="CHAR"),
    dict(name="QTY", table="T_DEMO", x64="N", length=6, scale=0, jdbc=BIGINT, type_name="BIGINT"),
    dict(name="PRICE", table="T_DEMO", x64="N", length=8, scale=2, jdbc=DECIMAL, type_name="DECIMAL"),
    dict(name="RATE", table="T_DEMO", x64="B", length=0, scale=0, jdbc=DOUBLE, type_name="DOUBLE"),
    dict(name="ACTIVE", table="T_DEMO", x64="L", length=1, scale=0, jdbc=BOOLEAN, type_name="BOOLEAN"),
    dict(name="BORN", table="T_DEMO", x64="D", length=8, scale=0, jdbc=DATE, type_name="DATE"),
    dict(name="SEEN", table="T_DEMO", x64="T", length=8, scale=0, jdbc=TIMESTAMP_WITH_TIMEZONE,
         type_name="TIMESTAMP WITH TIME ZONE"),
    dict(name="NOTES", table="T_DEMO", x64="M", length=0, scale=0, jdbc=LONGVARCHAR, type_name="LONGVARCHAR"),
]

# 2026-12-12 = epoch day 20,799; 2026-12-12T21:30:00Z = 1,797,111,000,000 ms (checked in self-test)
DAY_2026_12_12 = 20799
MS_2026_12_12T2130Z = 1797111000000
DAY_1970_01_01 = 0

LONG_TEXT = "x64base memo text that is long enough to travel in two chunks."


def conversations() -> list[tuple[str, list[tuple[str, str, str, bytes]]]]:
    """(title, [(name, direction, words, bytes)])."""
    c1 = [
        ("preamble", "C->S", "XWP\\0, major 1, minor 0", preamble()),
        ("HELLO", "C->S", "client x64base-jdbc 0.1.0, database cascade, options blank_as_null=0 fetch_size=500",
         hello("cascade", [("blank_as_null", "0"), ("fetch_size", "500")])),
        ("WELCOME", "S->C", "1.0, x64base_sqld 0.1.0, session 0x101, cancel key, LONG_CHUNK, params",
         welcome(SESSION_ID, CANCEL_KEY, [("database", "cascade"), ("access", "read_only"),
                                          ("max_frame", str(MAX_FRAME)), ("max_batch_rows", "5000"),
                                          ("accepted", "blank_as_null,fetch_size")])),
        ("AUTH", "C->S", "member.ai.regression with token 'tok-example' (example only, never a real token)",
         auth("member.ai.regression", "tok-example")),
        ("AUTH_OK", "S->C", "member.ai.regression, display 'Regression runner'",
         auth_ok("member.ai.regression", "Regression runner")),
        ("READY", "S->C", "idle", ready()),
    ]
    data = [
        [1, "Ada", 12, "12.5", 0.25, True, DAY_2026_12_12, MS_2026_12_12T2130Z, "short note"],
        [2, "", None, "-3", 1.0, False, DAY_1970_01_01, 0, ""],
    ]
    c2 = [
        ("QUERY", "C->S", "stmt 1, SELECT * FROM T_DEMO, fetch_size 2, no max_rows",
         query(1, "SELECT * FROM T_DEMO", 2, 0)),
        ("ROW_DESC", "S->C", "stmt 1, 9 columns I C N(6,0)->BIGINT N(8,2)->DECIMAL B L D T M",
         row_desc(1, COLS)),
        ("ROWS", "S->C", "stmt 1, 2 rows; row 2: blank C = '', blank N(6,0) = NULL, PRICE -3 -> '-3.00', "
                         "empty memo = tag 1 ''",
         rows(1, COLS, data)),
        ("COMPLETE", "S->C", "stmt 1, 2 rows sent, more=1", complete(1, 2, True)),
        ("READY", "S->C", "idle", ready()),
        ("FETCH", "C->S", "stmt 1, count 0 (= fetch_size)", fetch(1, 0)),
    ]
    long_row = [[3, "Grace", 7, "0.05", 2.5, True, DAY_2026_12_12, MS_2026_12_12T2130Z, LONG]]
    raw = LONG_TEXT.encode("utf-8")
    c2 += [
        ("ROWS", "S->C", "stmt 1, 1 row, NOTES is tag 2 (LONG); this frame ends with that row",
         rows(1, COLS, long_row)),
        ("LONG_CHUNK", "S->C", f"stmt 1, column 8, total {len(raw)}, first 32 bytes",
         long_chunk(1, 8, len(raw), False, raw[:32])),
        ("LONG_CHUNK", "S->C", "stmt 1, column 8, last chunk", long_chunk(1, 8, len(raw), True, raw[32:])),
        ("COMPLETE", "S->C", "stmt 1, 3 rows sent, more=0 (statement closed by server)", complete(1, 3, False)),
        ("READY", "S->C", "idle", ready()),
    ]
    blank_cols = [COLS[0], COLS[6]]
    c3 = [
        ("QUERY", "C->S", "stmt 2, SELECT ID, BORN FROM T_BLANK", query(2, "SELECT ID, BORN FROM T_BLANK")),
        ("ROW_DESC", "S->C", "stmt 2, ID INTEGER, BORN DATE", row_desc(2, blank_cols)),
        ("ROWS", "S->C", "stmt 2, 1 row before the blank date", rows(2, blank_cols, [[1, DAY_2026_12_12]])),
        ("ERROR", "S->C", "stmt 2, 22007 blank date without the D1 opt-in (ODBC wording)",
         error(2, "22007", "Blank date/logical is not NULL; explicit blank policy required")),
        ("READY", "S->C", "idle; connection still usable", ready()),
    ]
    c4 = [
        ("QUERY", "C->S", "stmt 3, same query on a blank_as_null=1 connection",
         query(3, "SELECT ID, BORN FROM T_BLANK")),
        ("ROW_DESC", "S->C", "stmt 3", row_desc(3, blank_cols)),
        ("NOTICE", "S->C", "stmt 3, 01000, attaches to the next ROWS",
         notice(3, "01000", "Blank date/logical returned as NULL by connection policy")),
        ("ROWS", "S->C", "stmt 3, 2 rows, second BORN NULL",
         rows(3, blank_cols, [[1, DAY_2026_12_12], [2, None]])),
        ("COMPLETE", "S->C", "stmt 3, 2 rows, more=0", complete(3, 2, False)),
        ("READY", "S->C", "idle", ready()),
    ]
    c5 = [
        ("QUERY", "C->S", "stmt 4, an INSERT on a read-only session",
         query(4, "INSERT INTO T_DEMO (ID) VALUES (9)")),
        ("ERROR", "S->C", "stmt 4, 25006 read-only (OW2 parity)",
         error(4, "25006", "read-only session: DML refused")),
        ("READY", "S->C", "idle", ready()),
        ("META", "C->S", "stmt 5, kind 1 tables, pattern 'T_%'", meta(5, 1, "T_%")),
        ("PING", "C->S", "nonce 42", ping(42)),
        ("PONG", "S->C", "nonce 42", pong(42)),
        ("READY", "S->C", "idle", ready()),
        ("CLOSE", "C->S", "stmt 1 (idempotent)", close(1)),
        ("BYE", "C->S", "empty payload; server closes", bye()),
    ]
    c6 = [
        ("AUTH failure", "S->C", "28000, one answer for every cause, then close (no READY)",
         error(0, "28000", "authentication failed")),
        ("version refused", "S->C", "08P01 for a client asking major 2, then close",
         error(0, "08P01", "unsupported protocol version", "server speaks 1.0")),
        ("unknown database", "S->C", "3D000 then close", error(0, "3D000", "unknown database 'nosuch'")),
        ("CANCEL preamble", "C->S", "new connection: preamble", preamble()),
        ("CANCEL", "C->S", "session 0x101 with its cancel key; server closes without reply",
         cancel(SESSION_ID, CANCEL_KEY)),
        ("canceled", "S->C", "on the target session: 57014, then READY",
         error(1, "57014", "statement canceled")),
    ]
    c7 = [
        ("HELLO", "C->S", "1.2 client, database cascade, read_only=0",
         frame("H", u16(1) + u16(2) + s("x64base-jdbc") + s("0.1.0") + s("cascade") + kv([("read_only", "0")]))),
        ("QUERY", "C->S", "stmt 6, autocommit UPDATE naming the row by its declared key",
         query(6, "UPDATE T_DEMO SET NAME = 'Ada L' WHERE ID = 1")),
        ("COMPLETE", "S->C", "stmt 6, 1 row affected, no ROW_DESC, tag UPDATE", complete(6, 1, False, "UPDATE")),
        ("READY", "S->C", "idle (autocommit: already committed)", ready()),
        ("QUERY", "C->S", "stmt 7, UPDATE of a table with no declared primary key",
         query(7, "UPDATE T_NOKEY SET NAME = 'x'")),
        ("ERROR", "S->C", "stmt 7, 55000 (7.7a): a keyless table is read-only over XWP",
         error(7, "55000", "Table T_NOKEY has no declared primary key; it is read-only over XWP")),
        ("READY", "S->C", "idle", ready()),
        ("TXN", "C->S", "op 2, autocommit off", txn(2)),
        ("READY", "S->C", "idle (no transaction until the first DML statement)", ready()),
        ("QUERY", "C->S", "stmt 8, DELETE by key", query(8, "DELETE FROM T_DEMO WHERE ID = 2")),
        ("COMPLETE", "S->C", "stmt 8, 1 row, tag DELETE", complete(8, 1, False, "DELETE")),
        ("READY", "S->C", "'T': in a transaction", ready("T")),
        ("TXN", "C->S", "op 4, rollback", txn(4)),
        ("READY", "S->C", "idle; the DELETE is undone", ready()),
    ]
    return [
        ("1. Connect, negotiate, authenticate", c1),
        ("2. Query with every 1.0 value type, a second batch and a chunked memo", c2),
        ("3. Blank date, default policy (D1): rows before it, then 22007", c3),
        ("4. Blank date with blank_as_null=1: NULL plus NOTICE 01000", c4),
        ("5. Read-only refusal, META, PING, CLOSE, BYE", c5),
        ("6. Connection-level errors and CANCEL", c6),
        ("7. XWP 1.2 writes by primary key: autocommit UPDATE, a keyless table, a transaction", c7),
    ]


# ---- decoder for --self-test (proves the frames parse back) -------------------------

def split_frames(stream: bytes) -> list[tuple[str, bytes]]:
    out, i = [], 0
    while i < len(stream):
        if stream[i:i + 4] == b"XWP\x00":
            out.append(("preamble", stream[i + 4:i + 8]))
            i += 8
            continue
        kind = chr(stream[i])
        (length,) = struct.unpack(">I", stream[i + 1:i + 5])
        if length < 4 or length > MAX_FRAME:
            raise ValueError(f"bad length {length} at {i}")
        out.append((kind, stream[i + 5:i + 1 + length]))
        i += 1 + length
    return out


def self_test() -> int:
    n = 0
    for _, frames in conversations():
        for name, direction, _, raw in frames:
            parsed = split_frames(raw)
            if len(parsed) != 1:
                print(f"FAIL {name}: {len(parsed)} frames parsed")
                return 1
            kind, payload = parsed[0]
            if kind != "preamble" and (raw[0:1].decode() != kind or len(payload) + 5 != len(raw)):
                print(f"FAIL {name}: framing mismatch")
                return 1
            if kind != "preamble" and (kind.isupper() != (direction == "C->S")):
                print(f"FAIL {name}: type case does not match direction {direction}")
                return 1
            n += 1
    for number in range(4):   # 2 was once written as the LONG tag
        assert cell(INTEGER, number) == u8(TAG_VALUE) + i32(number)
    assert cell(LONGVARCHAR, LONG) == u8(TAG_LONG)
    assert canonical_decimal("12.5", 2) == "12.50"
    assert canonical_decimal("-3", 2) == "-3.00"
    assert canonical_decimal("-0.00", 2) == "0.00"
    assert canonical_decimal("007", 0) == "7"
    import datetime as _dt
    assert (_dt.date(2026, 12, 12) - _dt.date(1970, 1, 1)).days == DAY_2026_12_12
    assert int(_dt.datetime(2026, 12, 12, 21, 30, tzinfo=_dt.timezone.utc).timestamp() * 1000) == MS_2026_12_12T2130Z
    print(f"self-test: PASS -- {n} frames parse back, canonical decimal rules hold")
    return 0


# ---- render -------------------------------------------------------------------------

def hexlines(raw: bytes, width: int = 16) -> list[str]:
    return ["    " + " ".join(f"{x:02x}" for x in raw[i:i + width]) for i in range(0, len(raw), width)]


def render() -> str:
    lines = [
        "XWP v1 golden frames (AIF-196 J0). GENERATED by tools/jdbc/xwp_vectors.py --write.",
        "Do not edit by hand; run --check in tests. Spec: docs/contracts/X64BASE_XWP_V1.md.",
        "Text license: CC BY 4.0 (ruling N-c), same as the spec.",
        f"Masked when comparing live servers: {MASKED}.",
        "Example token 'tok-example' is not a credential.",
        "",
    ]
    for title, frames in conversations():
        lines.append("=" * 78)
        lines.append(title)
        lines.append("=" * 78)
        for name, direction, words, raw in frames:
            lines.append(f"-- {name}  [{direction}]  {len(raw)} bytes")
            lines.append(f"   {words}")
            lines.extend(hexlines(raw))
        lines.append("")
    return "\n".join(lines).rstrip() + "\n"


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--write", action="store_true")
    g.add_argument("--check", action="store_true")
    g.add_argument("--self-test", action="store_true")
    a = ap.parse_args(argv)
    if a.self_test:
        return self_test()
    text = render()
    if a.write:
        VECTORS.write_text(text, encoding="ascii", newline="\n")
        print(f"wrote {VECTORS.relative_to(ROOT)} ({len(text.splitlines())} lines)")
        return 0
    if not VECTORS.exists() or VECTORS.read_text(encoding="ascii") != text:
        print(f"xwp-vectors: FAIL -- {VECTORS.relative_to(ROOT)} is missing or differs; run --write and review")
        return 1
    print("xwp-vectors: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
