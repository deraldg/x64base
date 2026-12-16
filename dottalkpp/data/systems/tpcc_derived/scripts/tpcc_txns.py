#!/usr/bin/env python3
"""TPC-C-derived transactions, backends, consistency conditions and replay (used by tpcc_bundle.py).

The five transactions follow TPC-C clause 2 (New-Order, Payment, Order-Status, Delivery,
Stock-Level). Every statement is plain SQL that both SQLite and SQLSEL accept: equality and range
WHERE, MIN/MAX/SUM/COUNT, GROUP BY, ORDER BY, INSERT ... VALUES, UPDATE ... SET col = col + n,
DELETE. Values go into the text as literals (one text runs on every backend; the ODBC driver binds
parameter markers as literals too). Money is computed with Decimal and rounded to the column's
scale, so both sides store the same value.

Determinism: the input stream (transaction type, keys, amounts) comes from its own seeded
generator and never depends on the database, and every timestamp is a logical clock (BASE_TS +
one second per transaction). One terminal on two backends therefore runs the same inputs, and the
outputs and final tables must match exactly (money within half a cent for SQLite's binary floats).
"""
from __future__ import annotations

import datetime as dt
import hashlib
import random
import re
import sqlite3
import subprocess
import threading
import time
from decimal import ROUND_HALF_UP, Decimal
from pathlib import Path

import tpcc_gen as tg

BASE_TS = dt.datetime(2026, 1, 2, 0, 0, 0)
MIX = [("new_order", 45), ("payment", 43), ("order_status", 4), ("delivery", 4), ("stock_level", 4)]


class Rollback(Exception):
    """The spec's 1% New-Order rollback (unused item number): a business rollback, not an error."""


class BackendError(Exception):
    pass


def q2(v) -> Decimal:
    return Decimal(str(v)).quantize(Decimal("0.01"), rounding=ROUND_HALF_UP)


def lit(v) -> str:
    if v is None:
        return "NULL"
    if isinstance(v, (int, Decimal)):
        return str(v)
    return "'" + str(v).replace("'", "''") + "'"


# ---------------------------------------------------------------- backends

class SqliteBackend:
    name = "sqlite"

    def __init__(self, path: Path):
        self.db = sqlite3.connect(str(path), isolation_level=None)

    def q(self, sql):
        return [[None if v is None else str(v) for v in r] for r in self.db.execute(sql).fetchall()]

    def x(self, sql):
        return self.db.execute(sql).rowcount

    def begin(self):
        self.db.execute("BEGIN")

    def commit(self):
        self.db.execute("COMMIT")

    def rollback(self):
        self.db.execute("ROLLBACK")

    def close(self):
        self.db.close()


SQLITE_TYPE = {"I": "INTEGER", "T": "TEXT"}


def sqlite_load(path: Path, feed_dir: Path):
    if path.exists():
        path.unlink()
    path.parent.mkdir(parents=True, exist_ok=True)
    db = sqlite3.connect(str(path))
    for n, cols in tg.TABLES.items():
        decl = []
        for c in cols:
            name, t = c.split()
            t = t.rstrip("?")
            decl.append(f"{name} {SQLITE_TYPE.get(t, 'NUMERIC' if t[0] == 'N' else 'TEXT')}")
        db.execute(f"CREATE TABLE {n} ({', '.join(decl)})")
        with (feed_dir / f"{n}.psv").open(encoding="utf-8") as f:
            next(f)
            rows = ([None if v == "\\N" else v for v in ln.rstrip("\n").split("|")] for ln in f)
            db.executemany(f"INSERT INTO {n} VALUES ({', '.join('?' * len(cols))})", rows)
    # Same leading keys as the engine's tags, so neither side is handed a better access path
    # than the transaction texts imply.
    for n, keys in {"customer": ["c_w_id, c_d_id, c_id", "c_w_id, c_d_id, c_last"],
                    "district": ["d_w_id, d_id"], "warehouse": ["w_id"], "item": ["i_id"],
                    "stock": ["s_w_id, s_i_id"], "orders": ["o_w_id, o_d_id, o_id", "o_w_id, o_d_id, o_c_id"],
                    "new_order": ["no_w_id, no_d_id, no_o_id"], "order_line": ["ol_w_id, ol_d_id, ol_o_id"],
                    "history": ["h_c_w_id, h_c_d_id, h_c_id"]}.items():
        for i, k in enumerate(keys):
            db.execute(f"CREATE INDEX ix_{n}_{i} ON {n} ({k})")
    db.commit()
    db.close()


class EnginePipeBackend:
    """The DotTalk++ engine as one long-lived process, statements written to its stdin and each
    followed by an ECHO marker, so the driver reads exactly that statement's output. Measured on
    Linux (cloud); this is the scripted-engine path, not ODBC."""
    name = "engine"

    def __init__(self, exe: str, cwd: Path, open_dts: Path, timeout_s: float = 600):
        self.timeout_s = timeout_s
        self.p = subprocess.Popen([exe], cwd=str(cwd), stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace",
                                  bufsize=1)
        self.n = 0
        for ln in open_dts.read_text(encoding="utf-8").splitlines():
            if ln.strip() and not ln.startswith("*"):
                self._send(ln)
        self._send("SET MODE SQL")

    def _send(self, line: str):
        self.n += 1
        mark = f"=={self.n}=="
        self.p.stdin.write(line + "\n" + f"ECHO {mark}\n")
        self.p.stdin.flush()
        out = []
        # A statement that never answers (e.g. an engine build that does not read a piped stdin
        # line by line) is killed after timeout_s, so a run cannot hang forever.
        dog = threading.Timer(self.timeout_s, self.p.kill)
        dog.start()
        try:
            while True:
                ln = self.p.stdout.readline()
                if not ln:
                    raise BackendError(f"engine gave no answer (exited, or killed after {self.timeout_s:.0f} s) "
                                       f"during: {line}\n" + "\n".join(out[-10:]))
                if mark in ln:
                    return out
                out.append(ln.rstrip("\n"))
        finally:
            dog.cancel()

    def q(self, sql):
        out = self._send("SQLSEL " + sql)
        rows, hdr = [], False
        for ln in out:
            body = ln[5:] if ln.startswith("sql> ") else ln
            body = body.strip()
            if not body or body.startswith("SQLSEL:"):
                continue
            if re.match(r"^\d+ row\(s\) selected\.$", body):
                return rows
            if not hdr:
                hdr = True
                continue
            rows.append([None if c.strip() in (".NULL.", "") else c.strip() for c in body.split(" | ")])
        raise BackendError(f"no result for: {sql}\n" + "\n".join(out[-6:]))

    def x(self, sql):
        out = self._send("SQLSEL " + sql)
        for ln in out:
            m = re.search(r"(?:INSERT|UPDATE|DELETE) staged (\d+) row", ln)
            if m:
                return int(m.group(1))
        raise BackendError(f"statement refused: {sql}\n" + "\n".join(out[-6:]))

    def _tx(self, verb, want):
        out = self._send("SQLSEL " + verb)
        if not any(want in ln for ln in out):
            raise BackendError(f"{verb} refused:\n" + "\n".join(out[-6:]))

    def begin(self):
        self._tx("BEGIN", "transaction begun")

    def commit(self):
        self._tx("COMMIT", "committed")

    def rollback(self):
        self._tx("ROLLBACK", "roll")

    def close(self):
        self.p.stdin.close()
        self.p.wait(timeout=60)


class OdbcBackend:
    """Python over ODBC (pyodbc, MIT; Derald's pick 2026-12-10: "Both, ODBC first"). The x64base
    driver opens a transaction at the first INSERT/UPDATE/DELETE when autocommit is off and ends
    it with SQLEndTran (pyodbc commit/rollback); BEGIN as SQL text is refused (0A000), so begin()
    does nothing. ACCESS=READWRITE is required for writes. Writes to tables with a CDX need the
    lmdb flavor of the driver, which maintains the tags in one LMDB transaction per commit."""
    name = "odbc"

    def __init__(self, conn_str: str):
        import pyodbc  # imported here so the SQLite and engine backends need no extra package
        self.err = pyodbc.Error
        self.cn = pyodbc.connect(conn_str, autocommit=False)
        self.cur = self.cn.cursor()

    @staticmethod
    def _cell(v):
        if v is None:
            return None
        if isinstance(v, float):
            return repr(v)
        if isinstance(v, (dt.date, dt.datetime)):
            return v.isoformat(sep=" ") if isinstance(v, dt.datetime) else v.isoformat()
        return str(v).rstrip() if isinstance(v, str) else str(v)

    def q(self, sql):
        try:
            self.cur.execute(sql)
            return [[self._cell(v) for v in r] for r in self.cur.fetchall()]
        except self.err as e:
            raise BackendError(f"{e} -- {sql}") from e

    def x(self, sql):
        try:
            self.cur.execute(sql)
            return self.cur.rowcount
        except self.err as e:
            raise BackendError(f"{e} -- {sql}") from e

    def begin(self):
        pass

    def commit(self):
        self.cn.commit()

    def rollback(self):
        self.cn.rollback()

    def close(self):
        try:
            self.cn.rollback()
        finally:
            self.cn.close()


# ---------------------------------------------------------------- inputs

class Inputs:
    """The seeded input stream: one dict per transaction, independent of the database."""

    def __init__(self, seed: int, w: int, nurand_c: dict, items: int, cust: int):
        self.r = random.Random(seed)
        self.w, self.c, self.items, self.cust = w, nurand_c, items, cust

    def nurand(self, a, x, y, c):
        return (((self.r.randint(0, a) | self.r.randint(x, y)) + c) % (y - x + 1)) + x

    def c_id(self):
        return self.nurand(1023, 1, self.cust, self.c["C_ID"])

    def c_last(self):
        return tg.last_name(self.nurand(255, 0, min(999, self.cust - 1), self.c["C_LAST_RUN"]))

    def customer(self):
        return {"c_last": self.c_last()} if self.r.randint(1, 100) <= 60 else {"c_id": self.c_id()}

    def next(self):
        k = self.r.randint(1, 100)
        for kind, share in MIX:
            if k <= share:
                break
            k -= share
        w = self.r.randint(1, self.w)
        d = self.r.randint(1, 10)
        if kind == "new_order":
            n = self.r.randint(5, 15)
            rbk = self.r.randint(1, 100) == 1
            lines = []
            for i in range(n):
                remote = self.w > 1 and self.r.randint(1, 100) == 1
                sw = self.r.choice([x for x in range(1, self.w + 1) if x != w]) if remote else w
                iid = self.items + 1 if (rbk and i == n - 1) else self.nurand(8191, 1, self.items, self.c["OL_I_ID"])
                lines.append([iid, sw, self.r.randint(1, 10)])
            return kind, {"w": w, "d": d, "c_id": self.c_id(), "lines": lines}
        if kind == "payment":
            remote = self.w > 1 and self.r.randint(1, 100) > 85
            cw = self.r.choice([x for x in range(1, self.w + 1) if x != w]) if remote else w
            cd = self.r.randint(1, 10) if remote else d
            return kind, {"w": w, "d": d, "c_w": cw, "c_d": cd, **self.customer(),
                          "amount": str(q2(Decimal(self.r.randint(100, 500000)) / 100))}
        if kind == "order_status":
            return kind, {"w": w, "d": d, **self.customer()}
        if kind == "delivery":
            return kind, {"w": w, "carrier": self.r.randint(1, 10)}
        return kind, {"w": w, "d": d, "threshold": self.r.randint(10, 20)}


# ---------------------------------------------------------------- transactions

def one(rows, what):
    if len(rows) != 1:
        raise BackendError(f"{what}: expected 1 row, got {len(rows)}")
    return rows[0]


def find_customer(b, w, d, inp):
    cols = "c_id, c_first, c_middle, c_last, c_balance, c_credit, c_discount, c_data"
    if "c_id" in inp:
        return one(b.q(f"SELECT {cols} FROM customer WHERE c_w_id = {w} AND c_d_id = {d} AND c_id = {inp['c_id']}"),
                   "customer by id")
    rows = b.q(f"SELECT {cols} FROM customer WHERE c_w_id = {w} AND c_d_id = {d} AND c_last = {lit(inp['c_last'])}"
               " ORDER BY c_first")
    if not rows:
        raise BackendError(f"no customer named {inp['c_last']}")
    return rows[(len(rows) + 1) // 2 - 1]  # position n/2 rounded up (clause 2.5.2.2)


def new_order(b, inp, ts):
    w, d, c = inp["w"], inp["d"], inp["c_id"]
    c_disc, c_last, c_credit = one(b.q(f"SELECT c_discount, c_last, c_credit FROM customer WHERE c_w_id = {w} "
                                       f"AND c_d_id = {d} AND c_id = {c}"), "customer")
    w_tax = one(b.q(f"SELECT w_tax FROM warehouse WHERE w_id = {w}"), "warehouse")[0]
    o_id, d_tax = one(b.q(f"SELECT d_next_o_id, d_tax FROM district WHERE d_w_id = {w} AND d_id = {d}"), "district")
    o_id = int(o_id)
    b.x(f"UPDATE district SET d_next_o_id = d_next_o_id + 1 WHERE d_w_id = {w} AND d_id = {d}")
    all_local = int(all(sw == w for _, sw, _ in inp["lines"]))
    b.x(f"INSERT INTO orders (o_id, o_d_id, o_w_id, o_c_id, o_entry_d, o_carrier_id, o_ol_cnt, o_all_local) "
        f"VALUES ({o_id}, {d}, {w}, {c}, {lit(ts)}, NULL, {len(inp['lines'])}, {all_local})")
    b.x(f"INSERT INTO new_order (no_o_id, no_d_id, no_w_id) VALUES ({o_id}, {d}, {w})")
    total, out_lines = Decimal(0), []
    for n, (iid, sw, qty) in enumerate(inp["lines"], 1):
        item = b.q(f"SELECT i_price, i_name, i_data FROM item WHERE i_id = {iid}")
        if not item:
            raise Rollback("Item number is not valid")
        price, i_name, i_data = item[0]
        s_qty, s_dist, s_data = one(b.q(f"SELECT s_quantity, s_dist_{d:02d}, s_data FROM stock WHERE s_i_id = {iid} "
                                        f"AND s_w_id = {sw}"), "stock")
        s_qty = int(s_qty)
        new_q = s_qty - qty if s_qty >= qty + 10 else s_qty - qty + 91
        b.x(f"UPDATE stock SET s_quantity = {new_q}, s_ytd = s_ytd + {qty}, s_order_cnt = s_order_cnt + 1, "
            f"s_remote_cnt = s_remote_cnt + {int(sw != w)} WHERE s_i_id = {iid} AND s_w_id = {sw}")
        amount = q2(Decimal(price) * qty)
        b.x(f"INSERT INTO order_line (ol_o_id, ol_d_id, ol_w_id, ol_number, ol_i_id, ol_supply_w_id, ol_delivery_d, "
            f"ol_quantity, ol_amount, ol_dist_info) VALUES ({o_id}, {d}, {w}, {n}, {iid}, {sw}, NULL, {qty}, "
            f"{amount}, {lit(s_dist)})")
        total += amount
        bg = "B" if ("ORIGINAL" in i_data and "ORIGINAL" in s_data) else "G"
        out_lines.append([iid, sw, i_name, qty, new_q, bg, str(q2(price)), str(amount)])
    total = q2(total * (1 - Decimal(c_disc)) * (1 + Decimal(w_tax) + Decimal(d_tax)))
    return {"o_id": o_id, "c_last": c_last, "c_credit": c_credit, "total": str(total), "lines": out_lines}


def payment(b, inp, ts):
    w, d, cw, cd, amt = inp["w"], inp["d"], inp["c_w"], inp["c_d"], inp["amount"]
    b.x(f"UPDATE warehouse SET w_ytd = w_ytd + {amt} WHERE w_id = {w}")
    w_name = one(b.q(f"SELECT w_name FROM warehouse WHERE w_id = {w}"), "warehouse")[0]
    b.x(f"UPDATE district SET d_ytd = d_ytd + {amt} WHERE d_w_id = {w} AND d_id = {d}")
    d_name = one(b.q(f"SELECT d_name FROM district WHERE d_w_id = {w} AND d_id = {d}"), "district")[0]
    c_id, c_first, _, c_last, bal, credit, _, c_data = find_customer(b, cw, cd, inp)
    new_bal = q2(Decimal(bal) - Decimal(amt))
    sets = f"c_balance = c_balance - {amt}, c_ytd_payment = c_ytd_payment + {amt}, c_payment_cnt = c_payment_cnt + 1"
    if credit == "BC":
        c_data = f"{c_id} {cd} {cw} {d} {w} {amt} {c_data}"[:500]
        sets += f", c_data = {lit(c_data)}"
    b.x(f"UPDATE customer SET {sets} WHERE c_w_id = {cw} AND c_d_id = {cd} AND c_id = {c_id}")
    b.x(f"INSERT INTO history (h_c_id, h_c_d_id, h_c_w_id, h_d_id, h_w_id, h_date, h_amount, h_data) "
        f"VALUES ({c_id}, {cd}, {cw}, {d}, {w}, {lit(ts)}, {amt}, {lit(w_name + '    ' + d_name)})")
    return {"c_id": int(c_id), "c_first": c_first, "c_credit": credit, "balance": str(new_bal),
            "c_data200": c_data[:200] if credit == "BC" else ""}


def order_status(b, inp, ts):
    w, d = inp["w"], inp["d"]
    c_id, c_first, _, c_last, bal, *_ = find_customer(b, w, d, inp)
    o_id = one(b.q(f"SELECT MAX(o_id) FROM orders WHERE o_w_id = {w} AND o_d_id = {d} AND o_c_id = {c_id}"),
               "last order")[0]
    o_id, entry, carrier = one(b.q(f"SELECT o_id, o_entry_d, o_carrier_id FROM orders WHERE o_w_id = {w} "
                                   f"AND o_d_id = {d} AND o_id = {o_id}"), "order")
    lines = b.q(f"SELECT ol_i_id, ol_supply_w_id, ol_quantity, ol_amount, ol_delivery_d FROM order_line "
                f"WHERE ol_w_id = {w} AND ol_d_id = {d} AND ol_o_id = {o_id} ORDER BY ol_number")
    return {"c_id": int(c_id), "balance": str(q2(bal)), "o_id": int(o_id), "entry": entry, "carrier": carrier,
            "lines": [[int(i), int(s), int(qy), str(q2(a)), dd] for i, s, qy, a, dd in lines]}


def delivery(b, inp, ts):
    w, carrier, done = inp["w"], inp["carrier"], []
    for d in range(1, 11):
        no = one(b.q(f"SELECT MIN(no_o_id) FROM new_order WHERE no_w_id = {w} AND no_d_id = {d}"), "min new order")[0]
        if no is None:
            done.append([d, None])  # skipped district (clause 2.7.4.2)
            continue
        o = int(no)
        b.x(f"DELETE FROM new_order WHERE no_w_id = {w} AND no_d_id = {d} AND no_o_id = {o}")
        c = one(b.q(f"SELECT o_c_id FROM orders WHERE o_w_id = {w} AND o_d_id = {d} AND o_id = {o}"), "order")[0]
        b.x(f"UPDATE orders SET o_carrier_id = {carrier} WHERE o_w_id = {w} AND o_d_id = {d} AND o_id = {o}")
        b.x(f"UPDATE order_line SET ol_delivery_d = {lit(ts)} WHERE ol_w_id = {w} AND ol_d_id = {d} AND ol_o_id = {o}")
        amt = q2(one(b.q(f"SELECT SUM(ol_amount) FROM order_line WHERE ol_w_id = {w} AND ol_d_id = {d} "
                         f"AND ol_o_id = {o}"), "order sum")[0] or 0)
        b.x(f"UPDATE customer SET c_balance = c_balance + {amt}, c_delivery_cnt = c_delivery_cnt + 1 "
            f"WHERE c_w_id = {w} AND c_d_id = {d} AND c_id = {c}")
        done.append([d, o, int(c), str(amt)])
    return {"delivered": done}


def stock_level(b, inp, ts):
    w, d, t = inp["w"], inp["d"], inp["threshold"]
    nxt = int(one(b.q(f"SELECT d_next_o_id FROM district WHERE d_w_id = {w} AND d_id = {d}"), "district")[0])
    rows = b.q(f"SELECT order_line.ol_i_id FROM order_line JOIN stock ON stock.s_i_id = order_line.ol_i_id "
               f"WHERE order_line.ol_w_id = {w} AND order_line.ol_d_id = {d} AND order_line.ol_o_id >= {nxt - 20} "
               f"AND order_line.ol_o_id < {nxt} AND stock.s_w_id = {w} AND stock.s_quantity < {t}")
    return {"next_o_id": nxt, "low_stock": len({r[0] for r in rows})}  # COUNT(DISTINCT) done here


TXN = {"new_order": new_order, "payment": payment, "order_status": order_status, "delivery": delivery,
       "stock_level": stock_level}
READ_ONLY = {"order_status", "stock_level"}


def run(b, inputs: Inputs, count: int, log_fh, start_seq: int = 0):
    """One terminal, no think or keying times. Returns per-type counts and times."""
    stats = {k: {"n": 0, "rollback": 0, "s": 0.0, "max_ms": 0.0} for k, _ in MIX}
    t_all = time.perf_counter()
    for i in range(count):
        seq = start_seq + i + 1
        kind, inp = inputs.next()
        ts = (BASE_TS + dt.timedelta(seconds=seq)).strftime("%Y-%m-%d %H:%M:%S")
        t0 = time.perf_counter()
        b.begin()
        try:
            out = TXN[kind](b, inp, ts)
            b.commit()
        except Rollback as e:
            b.rollback()
            out = {"rolled_back": str(e)}
            stats[kind]["rollback"] += 1
        except Exception:
            try:
                b.rollback()
            finally:
                raise
        ms = (time.perf_counter() - t0) * 1000
        s = stats[kind]
        s["n"] += 1
        s["s"] += ms / 1000
        s["max_ms"] = max(s["max_ms"], ms)
        log_fh.write(__import__("json").dumps({"seq": seq, "type": kind, "in": inp, "out": out,
                                               "ms": round(ms, 2)}) + "\n")
    return stats, time.perf_counter() - t_all


# ---------------------------------------------------------------- consistency + checksums

def _num(v):
    return Decimal(v) if v not in (None, "") else Decimal(0)


def consistency(b):
    """TPC-C consistency conditions 1-10 and 12 (clause 3.3.2), each computed from simple
    per-table aggregates and compared here. Condition 11 holds only on a fresh load and is reported
    separately. Returns [(id, ok, detail)]."""
    R = []

    def keyed(sql, nkey):
        return {tuple(int(x) for x in r[:nkey]): r[nkey:] for r in b.q(sql)}

    wh = keyed("SELECT w_id, w_ytd FROM warehouse", 1)
    dist = keyed("SELECT d_w_id, d_id, d_ytd, d_next_o_id FROM district", 2)
    dsum = keyed("SELECT d_w_id, SUM(d_ytd) FROM district GROUP BY d_w_id", 1)
    bad = [k for k in wh if q2(_num(wh[k][0])) != q2(_num(dsum.get(k, [0])[0]))]
    R.append(("C1", not bad, "W_YTD = sum(D_YTD)" + (f"; differ for {bad[:3]}" if bad else "")))

    omax = keyed("SELECT o_w_id, o_d_id, MAX(o_id) FROM orders GROUP BY o_w_id, o_d_id", 2)
    nos = keyed("SELECT no_w_id, no_d_id, MAX(no_o_id), MIN(no_o_id), COUNT(*) FROM new_order "
                "GROUP BY no_w_id, no_d_id", 2)
    bad = [k for k, v in dist.items()
           if not (int(v[1]) - 1 == int(omax[k][0]) and (k not in nos or int(v[1]) - 1 == int(nos[k][0])))]
    R.append(("C2", not bad, "D_NEXT_O_ID - 1 = max(O_ID) = max(NO_O_ID)" + (f"; differ for {bad[:3]}" if bad else "")))
    bad = [k for k, v in nos.items() if int(v[0]) - int(v[1]) + 1 != int(v[2])]
    R.append(("C3", not bad, "max(NO_O_ID) - min(NO_O_ID) + 1 = rows in NEW_ORDER" + (f"; differ for {bad[:3]}" if bad else "")))

    olc = keyed("SELECT o_w_id, o_d_id, SUM(o_ol_cnt) FROM orders GROUP BY o_w_id, o_d_id", 2)
    oln = keyed("SELECT ol_w_id, ol_d_id, COUNT(*) FROM order_line GROUP BY ol_w_id, ol_d_id", 2)
    bad = [k for k in olc if int(_num(olc[k][0])) != int(oln.get(k, [0])[0])]
    R.append(("C4", not bad, "sum(O_OL_CNT) = rows in ORDER_LINE" + (f"; differ for {bad[:3]}" if bad else "")))

    orders = keyed("SELECT o_w_id, o_d_id, o_id, o_c_id, o_carrier_id, o_ol_cnt FROM orders", 3)
    no_set = {tuple(int(x) for x in r) for r in b.q("SELECT no_w_id, no_d_id, no_o_id FROM new_order")}
    null_carrier = {k for k, v in orders.items() if v[1] is None}
    R.append(("C5", null_carrier == no_set, f"O_CARRIER_ID null <-> in NEW_ORDER ({len(null_carrier)} vs {len(no_set)})"))

    lines = keyed("SELECT ol_w_id, ol_d_id, ol_o_id, COUNT(*) FROM order_line GROUP BY ol_w_id, ol_d_id, ol_o_id", 3)
    bad = [k for k, v in orders.items() if int(v[2]) != int(lines.get(k, [0])[0])]
    R.append(("C6", not bad, "O_OL_CNT = lines of each order" + (f"; differ for {bad[:3]}" if bad else "")))

    undelivered = keyed("SELECT ol_w_id, ol_d_id, ol_o_id, COUNT(*) FROM order_line WHERE ol_delivery_d IS NULL "
                        "GROUP BY ol_w_id, ol_d_id, ol_o_id", 3)
    bad = [k for k in orders if (k in null_carrier) != (k in undelivered)
           or (k in undelivered and int(undelivered[k][0]) != int(lines[k][0]))]
    R.append(("C7", not bad, "OL_DELIVERY_D null <-> O_CARRIER_ID null" + (f"; differ for {bad[:3]}" if bad else "")))

    hw = keyed("SELECT h_w_id, SUM(h_amount) FROM history GROUP BY h_w_id", 1)
    bad = [k for k in wh if q2(_num(wh[k][0])) != q2(_num(hw.get(k, [0])[0]))]
    R.append(("C8", not bad, "W_YTD = sum(H_AMOUNT)" + (f"; differ for {bad[:3]}" if bad else "")))
    hd = keyed("SELECT h_w_id, h_d_id, SUM(h_amount) FROM history GROUP BY h_w_id, h_d_id", 2)
    bad = [k for k in dist if q2(_num(dist[k][0])) != q2(_num(hd.get(k, [0])[0]))]
    R.append(("C9", not bad, "D_YTD = sum(H_AMOUNT) per district" + (f"; differ for {bad[:3]}" if bad else "")))

    cust = keyed("SELECT c_w_id, c_d_id, c_id, c_balance, c_ytd_payment FROM customer", 3)
    hc = keyed("SELECT h_c_w_id, h_c_d_id, h_c_id, SUM(h_amount) FROM history GROUP BY h_c_w_id, h_c_d_id, h_c_id", 3)
    dsum_o = keyed("SELECT ol_w_id, ol_d_id, ol_o_id, SUM(ol_amount) FROM order_line WHERE ol_delivery_d IS NOT NULL "
                   "GROUP BY ol_w_id, ol_d_id, ol_o_id", 3)
    delivered = {}
    for (w, d, o), v in orders.items():
        if (w, d, o) in dsum_o:
            k = (w, d, int(v[0]))
            delivered[k] = delivered.get(k, Decimal(0)) + _num(dsum_o[(w, d, o)][0])
    bad10 = [k for k, v in cust.items()
             if q2(_num(v[0])) != q2(delivered.get(k, 0) - _num(hc.get(k, [0])[0]))]
    R.append(("C10", not bad10, "C_BALANCE = delivered OL_AMOUNT - H_AMOUNT" + (f"; differ for {bad10[:3]}" if bad10 else "")))
    bad12 = [k for k, v in cust.items() if q2(_num(v[0]) + _num(v[1])) != q2(delivered.get(k, 0))]
    R.append(("C12", not bad12, "C_BALANCE + C_YTD_PAYMENT = delivered OL_AMOUNT" + (f"; differ for {bad12[:3]}" if bad12 else "")))
    ocount = keyed("SELECT o_w_id, o_d_id, COUNT(*) FROM orders GROUP BY o_w_id, o_d_id", 2)
    c11 = {k: int(ocount[k][0]) - int(nos.get(k, [0, 0, 0])[2]) for k in ocount}
    R.append(("C11*", None, f"orders - new_order per district (2100 on a fresh load): {sorted(set(c11.values()))}"))
    return R


def norm_cell(v, t):
    if v is None:
        return ""
    t = t.rstrip("?")
    if t == "I":
        return str(int(Decimal(v)))
    if t.startswith("N"):
        return str(Decimal(v).quantize(Decimal(1).scaleb(-int(t.split(".")[1])), rounding=ROUND_HALF_UP))
    return str(v).rstrip()


def checksums(b):
    """Per table: row count and sha256 of the sorted normalized rows (all columns)."""
    res = {}
    for n, cols in tg.TABLES.items():
        names = [c.split()[0] for c in cols]
        types = [c.split()[1] for c in cols]
        rows = sorted("|".join(norm_cell(v, t) for v, t in zip(r, types))
                      for r in b.q(f"SELECT {', '.join(names)} FROM {n}"))
        h = hashlib.sha256("\n".join(rows).encode("utf-8")).hexdigest()
        res[n] = {"rows": len(rows), "sha256": h}
    return res
