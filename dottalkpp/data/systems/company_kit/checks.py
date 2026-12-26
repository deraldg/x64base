"""Checks on a generated year that hold for any company in the kit, asked of its SQLite file. A check counts what is wrong, so 0 is right."""
from __future__ import annotations

import re

from . import batch_checks, flow_checks, pay_checks
from .bom import Bom

# each kind of entry, and where its paper is. Money in and out has none: its lines name the order or the bill
PAPERS = " ".join(f"WHEN e.KIND = '{kind}' THEN {there}" for kind, there in {
    "MOVE": "EXISTS (SELECT 1 FROM MOVES m WHERE m.MOVE = e.SOURCE)", "HOURS": "EXISTS (SELECT 1 FROM RUN_STEPS s WHERE s.REPORT = e.SOURCE AND s.DONE_DAY = e.DAY)",
    "OFFPLAN": "EXISTS (SELECT 1 FROM RUNS r WHERE r.RUN = e.SOURCE)",
    "UNFINISHED": "SUBSTR(e.DAY, 1, 7) = e.SOURCE OR EXISTS (SELECT 1 FROM RUNS r WHERE r.RUN = e.SOURCE)",
    "BILL": "EXISTS (SELECT 1 FROM BILLS b WHERE b.BILL = e.SOURCE AND b.DAY = e.DAY)",
    "INVOICE": "EXISTS (SELECT 1 FROM INVOICES i WHERE i.INVOICE = e.SOURCE AND i.INVOICE = e.ENTRY AND i.DAY = e.DAY)",
    "WARRANTY": "EXISTS (SELECT 1 FROM INVOICES i WHERE i.INVOICE = e.SOURCE AND i.DAY = e.DAY)",
    "PAYRUN": "EXISTS (SELECT 1 FROM PAYRUNS p WHERE p.PAYRUN = e.SOURCE AND p.PAY_DAY = e.DAY)",
    "PAYTAX": "EXISTS (SELECT 1 FROM PAYRUNS p WHERE SUBSTR(p.PAYRUN, 1, 7) = e.SOURCE)",
    "LOAN": "SUBSTR(e.DAY, 1, 7) = e.SOURCE", "WEAR": "SUBSTR(e.DAY, 1, 7) = e.SOURCE", "OURTAX": "SUBSTR(e.DAY, 1, 4) = e.SOURCE",
    "SALESTAX": "EXISTS (SELECT 1 FROM SALESTAX t WHERE t.PERCENT > 0 AND e.SOURCE LIKE t.STATE || '____-__')",
    "OPENING": "e.SOURCE IS NULL", "COSTS": "e.SOURCE IS NULL", "RECEIVED": "e.SOURCE IS NULL", "APPLIED": "e.SOURCE IS NULL", "PAID": "e.SOURCE IS NULL"}.items())
SHELF_LINES = ("SELECT e.SOURCE, e.DAY, l.PART, l.PLANT, ROUND(SUM(l.QTY), 3), ROUND(SUM(l.AMOUNT), 2) FROM ENTRIES e JOIN ENTRY_LINES l USING (ENTRY) "
               "WHERE e.KIND = 'MOVE' AND l.ACCOUNT IN ('140000', '141000', '142000', '143000') GROUP BY 1, 2, 3, 4")

# what an order's lines come to as they were sent, which can be less than was ordered
SENT = "(SELECT SALESORDER, ORDERLINE LINE, -SUM(QTY) QTY FROM MOVES WHERE KIND = 'SHIPPED' GROUP BY 1, 2)"

# the forecast that a line's month was worked by: the latest one that had begun
IN_FORCE = "(SELECT MAX(g.FIRST_DAY) FROM FORECASTS g WHERE g.FIRST_DAY <= l.FOR_MONTH)"


def questions(co):
    """[(what must hold, SQL that counts where it does not)]"""
    businesses = ", ".join(repr(kind) for kind, *_x in co.TRADE_KINDS.values())
    regular = f", {co.TRADE_KINDS[co.REGULAR_KIND][0]!r}" if co.REGULARS else ""
    whole = not co.SENDS_WHAT_IT_HAS
    papers = PAPERS + (" WHEN e.KIND = 'CREDIT' THEN EXISTS (SELECT 1 FROM CREDITS c WHERE c.CREDIT = e.SOURCE AND c.DAY = e.DAY)" if co.TAKES_BACK else "")
    thrown = "WHEN 'THROWN' THEN m.QTY > 0 " if co.KEEPS else ""
    beside = "WHEN s.SOURCE = 'WITH' THEN NOT EXISTS (SELECT 1 FROM ALSO_MADE a JOIN BOMS b USING (BOM) WHERE a.PART = s.PART AND b.PLANT = s.PLANT) " if co.ALSO_MAKES else ""
    return [
        ("what is on the shelf = its moves added up, in number and in value",
         "SELECT COUNT(*) FROM STOCK s LEFT JOIN (SELECT PART, PLANT, SUM(QTY) Q, SUM(VALUE) V FROM MOVES GROUP BY 1, 2) m USING (PART, PLANT) "
         "WHERE ABS(s.ON_HAND - COALESCE(m.Q, 0)) > 0.0005 OR ABS(1.0 * s.ON_HAND * s.COST / s.COST_PER - COALESCE(m.V, 0)) > 0.05"),
        ("a move goes the way its kind says, from or to its shelf, and names what it was for",
         "SELECT COUNT(*) FROM MOVES m JOIN STOCK s USING (PART, PLANT) WHERE m.PLACE <> s.PLACE OR m.QTY = 0 OR m.QTY * m.VALUE < 0 OR CASE m.KIND "
         "WHEN 'OPENING' THEN m.QTY < 0 WHEN 'BOUGHT' THEN m.QTY < 0 WHEN 'BUILT' THEN m.QTY < 0 WHEN 'USED' THEN m.QTY > 0 "
         f"{thrown}"
         "WHEN 'SHIPPED' THEN m.QTY > 0 WHEN 'TRUCKED' THEN 0 ELSE 1 END OR (m.KIND = 'BOUGHT') <> (m.PURCHASE IS NOT NULL) "
         "OR (m.KIND IN ('USED', 'BUILT')) <> (m.RUN IS NOT NULL) OR (m.KIND = 'SHIPPED') <> (m.SALESORDER IS NOT NULL)"),
        ("a part's source fits: we buy it, make it here, or truck it from the plant that does" + (", or it comes out beside something we make" if beside else ""),
         "SELECT COUNT(*) FROM STOCK s JOIN PARTS p USING (PART) WHERE CASE WHEN s.SOURCE IN ('BUY', 'ORDER') THEN p.KIND NOT IN ('PART', 'GOODS') "
         "OR NOT EXISTS (SELECT 1 FROM OFFERS o WHERE o.PART = s.PART) OR s.MAKE_DAYS IS NOT NULL WHEN s.SOURCE = 'MAKE' THEN NOT EXISTS (SELECT 1 FROM BOMS b WHERE b.PART = s.PART "
         "AND b.PLANT = s.PLANT) OR s.MAKE_DAYS IS NULL WHEN s.SOURCE = 'TRUCK' THEN NOT EXISTS (SELECT 1 FROM STOCK o WHERE o.PART = s.PART "
         "AND o.SOURCE = 'MAKE') OR EXISTS (SELECT 1 FROM BOMS b WHERE b.PART = s.PART AND b.PLANT = s.PLANT) "
         f"{beside}ELSE 1 END"),
        ("a purchase is at the price its supplier offers, and due when that supplier needs",
         "SELECT COUNT(*) FROM PURCH_LINES l JOIN PURCHASES h USING (PURCHASE) LEFT JOIN OFFERS o ON o.PART = l.PART AND o.SUPPLIER = h.SUPPLIER "
         "WHERE o.PART IS NULL OR o.PRICE <> l.PRICE OR o.PRICE_PER <> l.PRICE_PER OR h.ORDERED <= h.ASKED "
         "OR JULIANDAY(h.DUE) - JULIANDAY(h.ASKED) - 1 - o.DAYS NOT BETWEEN 0 AND 5"),
        ("a purchase arrives once, whole, at its own plant, after it was ordered",
         "SELECT (SELECT COUNT(*) FROM MOVES m JOIN PURCHASES h USING (PURCHASE) JOIN PURCH_LINES l ON l.PURCHASE = m.PURCHASE AND l.LINE = m.PURCH_LINE "
         "WHERE h.ORDERED IS NULL OR m.DAY <= h.ORDERED OR m.PLANT <> h.PLANT OR m.PART <> l.PART OR m.QTY <> l.QTY) "
         "+ (SELECT COUNT(*) FROM (SELECT PURCHASE, COUNT(*) N, COUNT(DISTINCT PURCH_LINE) D, COUNT(DISTINCT MOVE) M FROM MOVES "
         "WHERE KIND = 'BOUGHT' GROUP BY 1) g WHERE N <> D OR M <> 1 OR N <> (SELECT COUNT(*) FROM PURCH_LINES l WHERE l.PURCHASE = g.PURCHASE))"),
        ("what we ordered, what came and what is billed agree: supplier, number and price",
         "SELECT (SELECT COUNT(*) FROM BILL_LINES b JOIN BILLS k USING (BILL) JOIN PURCHASES h ON h.PURCHASE = b.PURCHASE JOIN PURCH_LINES l "
         "ON l.PURCHASE = b.PURCHASE AND l.LINE = b.PURCH_LINE LEFT JOIN MOVES m ON m.PURCHASE = b.PURCHASE AND m.PURCH_LINE = b.PURCH_LINE "
         "WHERE k.SUPPLIER <> h.SUPPLIER OR m.MOVE IS NULL OR m.DAY >= k.DAY OR b.QTY <> m.QTY "
         "OR ABS(b.AMOUNT - 1.0 * l.QTY * l.PRICE / l.PRICE_PER) > 0.0051) "
         "+ (SELECT COUNT(*) - COUNT(DISTINCT PURCHASE || '/' || PURCH_LINE) FROM BILL_LINES)"),
        ("each bill is in the books as its lines add up, with no sales tax on top",
         "SELECT COUNT(*) FROM (SELECT b.BILL, b.SUPPLIER, b.DAY, SUM(l.AMOUNT) S FROM BILLS b LEFT JOIN BILL_LINES l USING (BILL) GROUP BY 1) x "
         "LEFT JOIN ENTRIES e ON e.KIND = 'BILL' AND e.SOURCE = x.BILL LEFT JOIN ENTRY_LINES a ON a.ENTRY = e.ENTRY AND a.ACCOUNT = '211000' "
         "WHERE x.S IS NULL OR a.AMOUNT IS NULL OR ABS(a.AMOUNT + x.S) > 0.004 OR a.BILL IS NOT x.BILL"),
        ("each bill is paid when it is due, no sooner, and none is late",
         "SELECT COUNT(*) FROM (SELECT DATE(b.DAY, '+' || s.PAY_DAYS || ' days') DUE, (SELECT MIN(z.DAY) FROM ENTRIES e JOIN ENTRY_LINES a USING (ENTRY) "
         "JOIN ENTRIES z ON z.ENTRY = a.SETTLED_BY WHERE e.KIND = 'BILL' AND e.SOURCE = b.BILL AND a.ACCOUNT = '211000') PAID FROM BILLS b JOIN SUPPLIERS s USING (SUPPLIER)) "
         "WHERE PAID < DUE OR JULIANDAY(PAID) - JULIANDAY(DUE) > 5 OR (PAID IS NULL AND DUE < (SELECT value || '-12-27' FROM s4style_meta WHERE key = 'year'))"),
        (f"an order is sent once, {'whole' if whole else 'and never more than was ordered'}, from its own plant, not before it came in, and never while its credit is blocked",
         "SELECT (SELECT COUNT(*) FROM MOVES m JOIN ORDERS o USING (SALESORDER) JOIN ORDER_LINES l ON l.SALESORDER = m.SALESORDER AND l.LINE = m.ORDERLINE "
         "WHERE m.DAY < o.DAY OR m.PLANT <> o.PLANT OR m.PART <> l.PART OR o.CREDIT = 'BLOCKED') "
         "+ (SELECT COUNT(*) FROM (SELECT SALESORDER, ORDERLINE LINE, SUM(QTY) Q FROM MOVES WHERE KIND = 'SHIPPED' GROUP BY 1, 2) g "
         "JOIN ORDER_LINES l USING (SALESORDER, LINE) "
         f"WHERE {'ABS(g.Q + l.QTY) > 0.0005' if whole else '-g.Q > l.QTY + 0.0005'}) "     # a line can come from two batches
         "+ (SELECT COUNT(*) FROM (SELECT SALESORDER, COUNT(DISTINCT ORDERLINE) D, COUNT(DISTINCT MOVE) M FROM MOVES "
         "WHERE KIND = 'SHIPPED' GROUP BY 1) g "
         f"WHERE M <> 1 OR D {'<>' if whole else '>'} (SELECT COUNT(*) FROM ORDER_LINES l WHERE l.SALESORDER = g.SALESORDER))"),
        ("an order is invoiced once, on the day it is sent or the workday after",
         "SELECT (SELECT COUNT(*) FROM INVOICES i LEFT JOIN (SELECT SALESORDER, MAX(DAY) SENT FROM MOVES WHERE KIND = 'SHIPPED' GROUP BY 1) m USING (SALESORDER) "
         "WHERE m.SENT IS NULL OR JULIANDAY(i.DAY) - JULIANDAY(m.SENT) NOT BETWEEN 0 AND 5) + (SELECT COUNT(*) - COUNT(DISTINCT SALESORDER) FROM INVOICES)"),
        ("each invoice is in the books as its order adds up, with shipping and sales tax",
         "SELECT COUNT(*) FROM (SELECT i.INVOICE, i.SALESORDER, SUM(q.QTY * l.PRICE) + o.SHIPPING + i.TAX S FROM INVOICES i JOIN ORDERS o USING (SALESORDER) "
         f"LEFT JOIN ORDER_LINES l USING (SALESORDER) LEFT JOIN {SENT} q USING (SALESORDER, LINE) GROUP BY 1) x LEFT JOIN ENTRY_LINES a ON a.ENTRY = x.INVOICE "
         "AND a.ACCOUNT = '121000' WHERE x.S IS NULL OR a.AMOUNT IS NULL OR ABS(a.AMOUNT - x.S) > 0.004 OR a.SALESORDER IS NOT x.SALESORDER"),
        ("a customer buys where their kind can: the web shop, the wholesale desk with terms and a limit, or direct",
         "SELECT (SELECT COUNT(*) FROM ORDERS o JOIN CUSTOMERS c USING (CUSTOMER) JOIN OUTLETS t USING (OUTLET) WHERE CASE t.CHANNEL WHEN 'WHOLESALE' "
         f"THEN c.PAY_DAYS IS NULL WHEN 'ONLINE' THEN c.KIND <> 'WEB' ELSE c.KIND NOT IN ('FAMILY', 'COUNTER'{regular}) END) "
         f"+ (SELECT COUNT(*) FROM CUSTOMERS WHERE (PAY_DAYS IS NULL) <> (CREDITLIMIT IS NULL) OR (PAY_DAYS IS NOT NULL) <> (KIND IN ({businesses})))"),
        ("an order's shipping is what its channel charges, and only businesses give an order number of their own",
         "SELECT COUNT(*) FROM ORDERS o JOIN CUSTOMERS c USING (CUSTOMER) JOIN OUTLETS t USING (OUTLET) JOIN CHANNELS h USING (CHANNEL) "
         "WHERE o.SHIPPING <> h.SHIPPING OR (o.THEIR_NO IS NOT NULL AND c.KIND IN ('FAMILY', 'WEB', 'COUNTER'))"),
        ("each entry names the paper it came from, and that paper is there",
         f"SELECT COUNT(*) FROM ENTRIES e WHERE NOT COALESCE(CASE {papers} END, 0)"),
        ("each move of parts is in the books: same day, parts, plants, numbers and values",
         f"SELECT (SELECT COUNT(*) FROM (SELECT MOVE, DAY, PART, PLANT, ROUND(SUM(QTY), 3) Q, ROUND(SUM(VALUE), 2) V FROM MOVES GROUP BY 1, 2, 3, 4 EXCEPT {SHELF_LINES})) "
         f"+ (SELECT COUNT(*) FROM ({SHELF_LINES} EXCEPT SELECT MOVE, DAY, PART, PLANT, ROUND(SUM(QTY), 3), ROUND(SUM(VALUE), 2) FROM MOVES GROUP BY 1, 2, 3, 4))"),
        ("what customers owe or paid ahead names its order, what we owe suppliers its bill, and what came without a bill its purchase",
         "SELECT COUNT(*) FROM ENTRY_LINES WHERE (ACCOUNT IN ('121000', '212000') AND SALESORDER IS NULL) OR (ACCOUNT = '211000') <> (BILL IS NOT NULL) "
         "OR (ACCOUNT = '219000' AND PURCH_LINE IS NULL) OR (PURCHASE IS NULL) <> (PURCH_LINE IS NULL)"),
        ("what is settled adds up to zero for its order or its bill, on the day of the last line of it",
         "SELECT (SELECT COUNT(*) FROM (SELECT l.SETTLED_BY, l.ACCOUNT, l.SALESORDER, l.BILL, SUM(l.AMOUNT) S, MAX(e.DAY) LAST, s.DAY FROM ENTRY_LINES l JOIN ENTRIES e USING (ENTRY) "
         "JOIN ENTRIES s ON s.ENTRY = l.SETTLED_BY GROUP BY 1, 2, 3, 4) WHERE ABS(S) > 0.004 OR LAST <> DAY) "
         "+ (SELECT COUNT(*) FROM ENTRY_LINES WHERE SETTLED_BY IS NOT NULL AND ACCOUNT NOT IN ('121000', '211000', '212000'))"),
        ("what is still open for an order or a bill is more than nothing",
         "SELECT COUNT(*) FROM (SELECT ACCOUNT, SALESORDER, BILL, SUM(AMOUNT) S FROM ENTRY_LINES WHERE SETTLED_BY IS NULL AND ACCOUNT IN ('121000', '211000', '212000') "
         "GROUP BY 1, 2, 3) WHERE CASE ACCOUNT WHEN '121000' THEN S ELSE -S END < 0.005"),
        ("one BOM for a part, plant and version, and no run opened before its first day",
         "SELECT (SELECT COUNT(*) - COUNT(DISTINCT PART || PLANT || VERSION) FROM BOMS) + (SELECT COUNT(*) FROM RUNS r "
         "JOIN BOMS b USING (BOM) WHERE r.OPENED < b.FROM_DAY)"),
        ("each forecast plans every month from its first day to the end of the year, for everything we make ahead of orders",
         "SELECT COUNT(*) FROM (SELECT f.FORECAST, f.FIRST_DAY, f.MADE_ON, l.PART, COUNT(l.FOR_MONTH) N, MIN(l.FOR_MONTH) A, MIN(COALESCE(l.WANTED, -1)) W, "
         "MIN(COALESCE(l.TO_MAKE, -1)) M FROM FORECASTS f LEFT JOIN FORECAST_LINES l USING (FORECAST) GROUP BY 1, 2, 3, 4) "
         "WHERE PART IS NULL OR A <> FIRST_DAY OR N <> 13 - SUBSTR(FIRST_DAY, 6, 2) OR MADE_ON > DATE(FIRST_DAY, '+4 days') OR W < 0 OR M < 0"),
        ("the shop started as many each month as the forecast of that month said",
         f"SELECT COUNT(*) FROM FORECAST_LINES l JOIN FORECASTS f USING (FORECAST) WHERE f.FIRST_DAY = {IN_FORCE} AND l.TO_MAKE <> (SELECT COUNT(*) FROM RUNS r "
         "JOIN BOMS b USING (BOM) WHERE b.PART = l.PART AND b.PLANT = l.PLANT AND SUBSTR(r.OPENED, 1, 7) = SUBSTR(l.FOR_MONTH, 1, 7))"),
        ("every Erg does some step, at its own plant",
         "SELECT (SELECT COUNT(*) FROM ERGS WHERE ERG NOT IN (SELECT ERG FROM BOM_STEPS)) + (SELECT COUNT(*) FROM BOM_STEPS s "
         "JOIN BOMS b USING (BOM) JOIN ERGS e USING (ERG) WHERE e.PLANT <> b.PLANT)"),
        ("every Erg has a spot, open hours, a skill and tools",
         "SELECT COUNT(*) FROM ERGS WHERE SPOTS < 1 OR HOURS <= 0 OR SKILL = '' OR TOOLS = ''"),
        ("steps count 1, 2, 3; each hands on something new, and the last one makes the part itself",
         "SELECT COUNT(*) FROM (SELECT s.BOM, COUNT(*) N, MIN(STEP) A, MAX(STEP) Z, COUNT(DISTINCT MAKES) K FROM BOM_STEPS s "
         "GROUP BY 1) t JOIN BOMS b USING (BOM) JOIN PARTS x USING (PART) JOIN BOM_STEPS e ON e.BOM = b.BOM "
         "AND e.STEP = t.Z WHERE A <> 1 OR Z <> N OR K <> N OR e.MAKES <> x.NAME"),
        ("a run has the steps and the parts of its BOM, each part at the same step",
         "SELECT COUNT(*) FROM RUNS r WHERE EXISTS (SELECT STEP FROM BOM_STEPS b WHERE b.BOM = r.BOM EXCEPT "
         "SELECT STEP FROM RUN_STEPS s WHERE s.RUN = r.RUN) OR EXISTS (SELECT STEP FROM RUN_STEPS s WHERE s.RUN = r.RUN EXCEPT "
         "SELECT STEP FROM BOM_STEPS b WHERE b.BOM = r.BOM) OR EXISTS (SELECT LINE, PART, STEP FROM BOM_LINES b "
         "WHERE b.BOM = r.BOM EXCEPT SELECT LINE, PART, STEP FROM RUN_PARTS p WHERE p.RUN = r.RUN) OR EXISTS (SELECT LINE, PART, "
         "STEP FROM RUN_PARTS p WHERE p.RUN = r.RUN EXCEPT SELECT LINE, PART, STEP FROM BOM_LINES b WHERE b.BOM = r.BOM)"),
        ("a step's report is all there or not there, never before the step ahead of it",
         "SELECT (SELECT COUNT(*) FROM RUN_STEPS WHERE (DONE_DAY IS NULL) + (MINUTES IS NULL) + (GOOD IS NULL) + (SCRAP IS NULL) "
         "+ (REPORT IS NULL) NOT IN (0, 5)) + (SELECT COUNT(*) FROM RUN_STEPS b JOIN RUN_STEPS a ON a.RUN = b.RUN "
         "AND a.STEP = b.STEP - 1 WHERE b.REPORT IS NOT NULL AND (a.REPORT IS NULL OR a.DONE_DAY > b.DONE_DAY))"),
    ]


def circles(conn):
    """BOMs that need themselves, at any depth. Asking one for its cost would never end."""
    return conn.execute("WITH RECURSIVE inside (TOP, PART) AS (SELECT b.PART, l.PART FROM BOMS b JOIN BOM_LINES l USING (BOM) UNION "
                        "SELECT i.TOP, l.PART FROM inside i JOIN BOMS b ON b.PART = i.PART JOIN BOM_LINES l USING (BOM)) "
                        "SELECT COUNT(*) FROM inside WHERE TOP = PART").fetchone()[0]


def wrong_costs(conn, co):
    """BOMs whose cost, worked out from the bought parts and labor up, is not the standard cost in the books."""
    books = conn.execute("SELECT b.BOM, s.COST FROM BOMS b JOIN STOCK s USING (PART, PLANT)").fetchall()
    return sum(abs(Bom(conn, bom, co).cost() - cost) > 0.004 for bom, cost in books)


def wrong_weights(conn, co):
    """Things we make whose weight is not that of their parts."""
    made = [row for row in conn.execute("SELECT PART, WEIGHT FROM PARTS WHERE KIND IN ('MADEPART', 'PRODUCT')") if row[0] not in co.BYPRODUCTS]
    return sum(abs(Bom.of(conn, part, co).weight() - pounds) > 0.001 for part, pounds in made) + (not made)


def orphans(conn, tables):
    """Rows of our own tables that point at something that is not there."""
    bad = 0
    for table, what in tables.items():
        for cols, parent, keys in what["fks"]:
            on = " AND ".join(f"p.{k} = t.{c}" for c, k in zip(cols, keys))
            bad += conn.execute(f"SELECT COUNT(*) FROM {table} t WHERE t.{cols[0]} IS NOT NULL "
                                f"AND NOT EXISTS (SELECT 1 FROM {parent} p WHERE {on})").fetchone()[0]
    return bad


def wrong_kinds(conn, lines):
    """Accounts whose kind is not that of the statement they stand in."""
    parts = (("INCOME", lines.INCOME), ("COST", set(lines.PROFIT) - set(lines.INCOME)), ("OWN", lines.OWN), ("OWE", lines.OWE),
             ("OWNERS", lines.OWNERS), ("INSIDE", lines.MOVES_ONLY))
    want = {a: kind for kind, inside in parts for x in inside for a in lines.ALL[x][0]}
    return len(set(want.items()) ^ set(conn.execute("SELECT ACCOUNT, KIND FROM ACCOUNTS")))


def season_misses(conn, co):
    """How many are wanted per month of the year against each line's season table, within one."""
    off = 0
    for line in co.LINES.values():
        got = dict(conn.execute(
            f"SELECT CAST(SUBSTR(o.WANTED, 6, 2) AS INTEGER), SUM(l.QTY) FROM ORDERS o JOIN ORDER_LINES l USING (SALESORDER) "
            f"WHERE l.PART IN ({', '.join('?' * len(line['builds']))}) AND SUBSTR(o.WANTED, 1, 4) = "
            f"(SELECT value FROM s4style_meta WHERE key = 'year') GROUP BY 1", list(line["builds"])))
        off += sum(abs(got.get(m, 0) - line["a_year"] * pct / 100) >= 1 for m, pct in enumerate(line["season"], 1))
        off += sum(got.values()) != line["a_year"]
    return off


def low_guesses(conn, co):
    """Months for which a forecast expects fewer than were ordered already on the day it was made."""
    bad = 0
    for line in co.LINES.values():
        if line["base"]:
            bad += conn.execute(
                f"SELECT COUNT(*) FROM FORECASTS f JOIN FORECAST_LINES l USING (FORECAST) WHERE l.PART = ? AND l.WANTED < (SELECT COALESCE(SUM(x.QTY), 0) FROM ORDERS o "
                f"JOIN ORDER_LINES x USING (SALESORDER) WHERE x.PART IN ({', '.join('?' * len(line['builds']))}) AND o.DAY <= f.MADE_ON "
                f"AND SUBSTR(o.WANTED, 1, 7) = SUBSTR(l.FOR_MONTH, 1, 7))", [line["base"], *line["builds"]]).fetchone()[0]
    return bad


def cut_short(conn):
    """Texts longer than their field, and numbers with more decimals than theirs. x64base refuses a table for such a text and cuts such a number; SQLite keeps both."""
    bad = 0
    for (table,) in conn.execute("SELECT name FROM sqlite_master WHERE type = 'table'").fetchall():
        for _i, field, kind, *_rest in conn.execute(f"PRAGMA table_info({table})").fetchall():
            if m := re.search(r"CHAR\((\d+)\)", kind.upper()):
                bad += conn.execute(f"SELECT COUNT(*) FROM {table} WHERE LENGTH({field}) > {m[1]}").fetchone()[0]
            elif m := re.search(r"\(\d+, ?(\d+)\)", kind):
                bad += conn.execute(f"SELECT COUNT(*) FROM {table} WHERE ABS({field} - ROUND({field}, {m[1]})) > 1e-7").fetchone()[0]
    return bad


def run(conn, co, people, tables, lines):
    """Every check: [(what must hold, how many times it does not)]. The books have their own list, books.checks()."""
    loops = circles(conn)
    return [(name, conn.execute(sql).fetchone()[0]) for name, sql in questions(co)] + [
        ("everything that names a part, plant, run, order or person points at something that is there", orphans(conn, tables)),
        ("no BOM needs itself", loops),
        ("each BOM's cost, worked out from bought parts and labor, is its planned cost", loops or wrong_costs(conn, co)),
        ("what we make weighs what its parts do", loops or wrong_weights(conn, co)),
        ("the statements use each account as the kind it is", wrong_kinds(conn, lines)),
        ("what is wanted per month follows each line's season table", season_misses(conn, co)),
        ("no forecast expects fewer than are ordered already", low_guesses(conn, co)),
        ("every text and number fits its field", cut_short(conn))] + (batch_checks.checks(conn, co) if co.KEEPS else []) + flow_checks.checks(conn, co) + pay_checks.checks(conn, people)


def report(results):
    """Print them. Returns how many failed."""
    for name, n in results:
        print(f"{'PASS' if n == 0 else 'FAIL'}  {name}  ({n})")
    bad = sum(n != 0 for _name, n in results)
    print(f"{len(results) - bad}/{len(results)} checks pass")
    return bad
