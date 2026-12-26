"""Checks for a company whose goods don't wait: they come on fixed days, some are lost or held for a test, and a store gets what
there is. Each check is only asked of a company that does that. A check counts what is wrong, so 0 is right."""
from __future__ import annotations

import datetime as dt
from collections import Counter, defaultdict

from .workdays import Calendar


def pickups(conn, co, calendar, year):
    """Pickups that came on another day, from another supplier, or with too much or too little in them, and ones that never came."""
    first = conn.execute("SELECT MIN(DAY) FROM MOVES WHERE KIND <> 'OPENING'").fetchone()[0]
    begins, last = calendar.add(dt.date.fromisoformat(first), 2), dt.date(year, 12, 31)      # the shop asks two workdays ahead
    want, got, bad = defaultdict(list), defaultdict(list), 0
    names = {key: row[0] for key, row in co.SUPPLIERS.items()}
    for i in range(366):
        day = dt.date(year, 1, 1) + dt.timedelta(days=i)
        for weekday, key, part, qty in co.PICKUPS:
            comes = calendar.on_or_after(day)
            if day.weekday() == weekday and begins <= comes <= last:
                want[str(comes), names[key], part].append(qty)
    parts = sorted({part for _weekday, _key, part, _qty in co.PICKUPS})
    for day, name, part, qty in conn.execute(
            f"SELECT m.DAY, s.NAME, m.PART, m.QTY FROM MOVES m JOIN PURCHASES p USING (PURCHASE) JOIN SUPPLIERS s USING (SUPPLIER) "
            f"WHERE m.KIND = 'BOUGHT' AND m.PART IN ({', '.join('?' * len(parts))})", parts):
        got[day, name, part].append(qty)
    for key in set(want) | set(got):
        a, b = sorted(want[key]), sorted(got[key])
        bad += len(a) != len(b) or any(abs(y / x - 1) > co.PICKUP_SWING + 0.001 for x, y in zip(a, b))
    return bad


def short_for_no_reason(conn, co):
    """Orders that got less than they asked for while a full pack was free on the shelf. It goes through every move again."""
    ordered = defaultdict(dict)
    for order, line, part, plant, qty, wanted, credit in conn.execute(
            "SELECT SALESORDER, LINE, PART, PLANT, QTY, WANTED, CREDIT FROM ORDER_LINES JOIN ORDERS USING (SALESORDER)"):
        if credit in ("PASSED", "RELEASED"):
            ordered[order][line] = (part, plant, qty, wanted)
    answered = dict(conn.execute("SELECT BATCH, CASE WHEN RESULT = 'PASSED' THEN ANSWERED END FROM TESTS")) if co.TESTED else {}
    old_enough = {batch: str(dt.date.fromisoformat(made) + dt.timedelta(days=co.AGES[part])) for batch, part, made in
                  (conn.execute("SELECT BATCH, PART, MADE FROM BATCHES") if co.AGES else ()) if part in co.AGES}
    moves, days = defaultdict(list), [day for day, in conn.execute("SELECT DISTINCT DAY FROM ENTRIES ORDER BY 1")]
    for day, *move in conn.execute("SELECT DAY, PART, PLANT, COALESCE(BATCH, ''), QTY, KIND, SALESORDER, ORDERLINE FROM MOVES ORDER BY DAY, MOVE, LINE"):
        moves[day].append(move)
    due = defaultdict(list)
    for order, lines in ordered.items():
        for line, (part, plant, qty, wanted) in lines.items():
            due[wanted].append((order, line, part, plant, qty))
    shelf, sent, bad = defaultdict(float), Counter(), 0
    for day in days:
        for part, plant, batch, qty, kind, order, line in moves[day]:
            shelf[part, plant, batch] += qty
            if kind == "SHIPPED":
                sent[order, line] -= qty
        free = Counter()        # at the end of the day: the orders of a day go out after everything that comes in
        for (part, plant, batch), qty in shelf.items():
            if (batch not in answered or (answered[batch] or "9") <= day) and old_enough.get(batch, "") <= day:
                free[part, plant] += qty
        bad += sum(sent[order, line] < qty - 0.0005 and free[part, plant] >= co.STANDING_PACK for order, line, part, plant, qty in due[day])
    return bad


def not_the_first_to_run_out(conn, co):
    """Runs of goods that share a main input, where another one had less left for a usual week and everything it needs was here. What is made
    from leftovers (LEFTOVER) is right only when each of those had enough, and then nothing else is.
    It goes through the year again: a run is chosen in the morning, after what is too old is out, and what came in or was finished is on the shelf."""
    together = defaultdict(list)
    for (part, plant), (main_input, _lot) in co.MADE_FROM.items():
        together[main_input, plant].append(part)
    a_week, bad = Counter(), 0
    for part, qty in conn.execute("SELECT PART, QTY FROM STANDING_LINES"):
        a_week[part] += qty
    begun, over, in_day, parts = defaultdict(list), {}, defaultdict(list), defaultdict(dict)
    for run, part, plant, qty, opened in conn.execute("SELECT RUN, PART, PLANT, QTY, OPENED FROM RUNS JOIN BOMS USING (BOM) ORDER BY RUN"):
        begun[opened].append((run, part, plant, qty))
    for run, part, qty in conn.execute("SELECT RUN, PART, QTY FROM RUN_PARTS"):
        parts[run][part] = qty
    for run, day in conn.execute("SELECT RUN, DAY FROM MOVES WHERE KIND = 'BUILT'"):
        over[run] = day
    for day, part, plant, qty, kind in conn.execute("SELECT DAY, PART, PLANT, QTY, KIND FROM MOVES"):
        in_day[day].append((part, plant, qty, kind in ("THROWN", "BOUGHT", "BUILT")))
    a_lot = {part: parts[run] for some in begun.values() for run, part, _plant, _qty in some}      # what one run of each takes
    shelf, open_runs = defaultdict(float), {}
    for day in sorted(set(in_day) | set(begun)):
        for part, plant, qty, morning in in_day[day]:
            shelf[part, plant] += qty if morning else 0
        open_runs = {run: r for run, r in open_runs.items() if over.get(run, "9") > day}
        taken = Counter()
        for run, part, plant, qty in begun[day]:
            group = next((g for (_main, where), g in together.items() if part in g and where == plant), [part])
            if len(group) > 1:
                left = {x: (shelf[x, plant] + sum(q for p, w, q in open_runs.values() if (p, w) == (x, plant))) / a_week[x] for x in group}
                main_input = co.MADE_FROM[part, plant][0]
                here = {x for x in group if all(p == main_input or shelf[p, plant] - taken[p, plant] >= q - 0.001 for p, q in a_lot.get(x, {0: 9e9}).items())}
                least = min((left[x] for x in here if x not in co.LEFTOVER), default=0)
                if part in co.LEFTOVER:
                    bad += least < co.LEFTOVER[part] - 1e-6
                else:
                    bad += least < left[part] - 1e-6 or any(left[part] > co.LEFTOVER[x] + 1e-6 for x in here if x in co.LEFTOVER)
            for p, q in parts[run].items():
                taken[p, plant] += q
            open_runs[run] = (part, plant, qty)
        for part, plant, qty, morning in in_day[day]:
            shelf[part, plant] += 0 if morning else qty
    return bad


def standing_orders(conn, co, calendar):
    """(orders on the wrong day or twice in a week, order lines or customers that do not fit their standing order)"""
    weekday, customer, usual, begins = {}, {}, defaultdict(dict), {}
    for number, who, day in conn.execute("SELECT STANDING, CUSTOMER, WEEKDAY FROM STANDING_ORDERS"):
        weekday[number], customer[number] = day - 1, who
    for number, part, qty, first in conn.execute("SELECT STANDING, PART, QTY, FROM_DAY FROM STANDING_LINES"):
        usual[number][part], begins[number, part] = qty, first
    weeks, off, odd, month = Counter(), 0, 0, {}        # month: order -> its standing order, the month it is meant for, the day it is wanted
    for order, number, who, wanted in conn.execute("SELECT SALESORDER, STANDING, CUSTOMER, WANTED FROM ORDERS WHERE STANDING IS NOT NULL"):
        day = dt.date.fromisoformat(wanted)
        meant = next(d for d in (day - dt.timedelta(days=i) for i in range(7)) if d.weekday() == weekday[number])     # before a holiday moved it
        off += calendar.on_or_after(meant) != day
        weeks[number, meant] += 1
        odd += who != customer[number]
        month[order] = number, meant.month, wanted
    for order, part, qty in conn.execute("SELECT SALESORDER, PART, QTY FROM ORDER_LINES"):
        if order in month:
            number, m, wanted = month[order]
            odd += wanted < begins.get((number, part), "")
            about = usual[number].get(part, 0) * co.STANDING_SEASON[m - 1] / 100 * 12
            odd += abs(qty - about) > about * co.STANDING_SWING + co.STANDING_PACK / 2 + 0.001 or qty % co.STANDING_PACK != 0
    return off + sum(n - 1 for n in weeks.values()), odd


def checks(conn, co):
    """[(what must hold, how many times it does not)]"""
    def one(sql):
        return conn.execute(sql).fetchone()[0]
    year, out = int(one("SELECT value FROM s4style_meta WHERE key = 'year'")), []
    calendar = Calendar(dt.date(year - 1, 10, 1), dt.date(year + 1, 3, 1))
    last = "(SELECT MAX(DAY) FROM ENTRIES)"
    if co.PICKUPS:
        out.append(("every pickup came on its day, from its own supplier, with about as much as usual", pickups(conn, co, calendar, year)))
    if co.MADE_FROM:
        out.append(("a run was never put off while there was enough of its main input: each one opened the day it could be",
                    one("SELECT COUNT(*) FROM RUNS r JOIN BOMS b USING (BOM) JOIN (SELECT RUN, MIN(DAY) DAY FROM MOVES WHERE KIND = 'USED' GROUP BY 1) m USING (RUN) "
                        f"WHERE b.PART IN ({', '.join(repr(m) for m, _w in co.MADE_FROM)}) AND m.DAY <> r.OPENED")))
    if len({main_input for main_input, _lot in co.MADE_FROM.values()}) < len(co.MADE_FROM):
        out.append(("of the goods that share a main input, each run made the one that would run out first" + (", or used what they left" if co.LEFTOVER else ""), not_the_first_to_run_out(conn, co)))
    if co.LOSES:
        within = " ".join(f"WHEN '{m}' THEN s.SCRAP NOT BETWEEN r.QTY * {low} / 100.0 - 1 AND r.QTY * {high} / 100.0 + 1" for m, (low, high) in co.LOSES.items())
        last_step = "JOIN BOMS b USING (BOM) JOIN RUN_STEPS s ON s.RUN = r.RUN AND s.STEP = (SELECT MAX(STEP) FROM RUN_STEPS x WHERE x.RUN = r.RUN)"
        out += [("what a run lost is what its kind can lose, and good and lost make the whole run",
                 one(f"SELECT COUNT(*) FROM RUNS r {last_step} WHERE s.DONE_DAY IS NOT NULL AND (ABS(s.GOOD + s.SCRAP - r.QTY) > 0.0005 OR CASE b.PART {within} ELSE s.SCRAP <> 0 END)")),
                ("only the good ones of a run went on the shelf",
                 one(f"SELECT COUNT(*) FROM RUNS r {last_step} LEFT JOIN (SELECT RUN, PART, SUM(QTY) Q FROM MOVES WHERE KIND = 'BUILT' GROUP BY 1, 2) m ON m.RUN = r.RUN AND m.PART = b.PART "
                     "WHERE COALESCE(m.Q, 0) <> COALESCE(s.GOOD, 0)"))]
    if co.ALSO_MAKES:
        out += [("what comes out beside a run's main thing goes on the shelf with it, as much as the BOM says",
                 one("SELECT (SELECT COUNT(*) FROM RUNS r JOIN ALSO_MADE a USING (BOM) JOIN BOMS b USING (BOM) JOIN MOVES m ON m.RUN = r.RUN AND m.KIND = 'BUILT' AND m.PART = b.PART "
                     "LEFT JOIN (SELECT MOVE, PART, SUM(QTY) Q FROM MOVES GROUP BY 1, 2) x ON x.MOVE = m.MOVE AND x.PART = a.PART WHERE x.Q IS NULL OR ABS(x.Q - a.QTY * r.QTY) > 0.002) "
                     "+ (SELECT COUNT(*) FROM MOVES m JOIN RUNS r USING (RUN) JOIN BOMS b USING (BOM) WHERE m.KIND = 'BUILT' AND m.PART <> b.PART "
                     "AND NOT EXISTS (SELECT 1 FROM ALSO_MADE a WHERE a.BOM = r.BOM AND a.PART = m.PART))"))]
    if co.AGES:
        young = " ".join(f"WHEN '{m}' THEN {days}" for m, days in co.AGES.items())
        out.append(("nothing is used or sent before it is old enough",
                    one(f"SELECT COUNT(*) FROM MOVES m JOIN BATCHES b USING (BATCH) WHERE m.KIND IN ('USED', 'SHIPPED') AND JULIANDAY(m.DAY) - JULIANDAY(b.MADE) < CASE b.PART {young} ELSE 0 END")))
    if co.TESTED:
        names = ", ".join(repr(m) for m in co.TESTED)
        out += [("every batch we make that needs a test has one, taken the day it was made",
                 one(f"SELECT COUNT(*) FROM BATCHES b JOIN MOVES m ON m.BATCH = b.BATCH AND m.KIND = 'BUILT' LEFT JOIN TESTS t ON t.BATCH = b.BATCH "
                     f"WHERE (b.PART IN ({names})) <> (t.BATCH IS NOT NULL) OR t.TAKEN <> b.MADE")),
                ("a test has a day and an answer together, and waits only when it was taken in the last days of the year",
                 one(f"SELECT COUNT(*) FROM TESTS WHERE (ANSWERED IS NULL) <> (RESULT IS NULL) OR ANSWERED <= TAKEN OR (RESULT IS NULL AND JULIANDAY({last}) - JULIANDAY(TAKEN) > 6)")),
                ("nothing leaves a batch before its test has passed",
                 one("SELECT COUNT(*) FROM MOVES m JOIN TESTS t USING (BATCH) WHERE m.KIND NOT IN ('BUILT', 'THROWN') AND (t.RESULT IS NOT 'PASSED' OR m.DAY < t.ANSWERED)")),
                ("a batch that failed is thrown out whole, the day the answer comes",
                 one("SELECT COUNT(*) FROM TESTS t JOIN MOVES b ON b.BATCH = t.BATCH AND b.KIND = 'BUILT' LEFT JOIN MOVES m ON m.BATCH = t.BATCH AND m.KIND = 'THROWN' "
                     "WHERE t.RESULT = 'FAILED' AND (m.QTY IS NOT -b.QTY OR m.DAY IS NOT t.ANSWERED)"))]
    if co.STANDING:
        off, odd = standing_orders(conn, co, calendar)
        out += [("a standing order comes once a week, for its own weekday or the workday after a holiday", off),
                ("an order from a standing order is its customer's, for the usual goods, within the usual swing for the month", odd)]
    if co.SENDS_WHAT_IT_HAS:
        out += [("a wholesale order goes out on the day it is wanted, or never",
                 one("SELECT COUNT(*) FROM MOVES m JOIN ORDERS o USING (SALESORDER) JOIN OUTLETS t USING (OUTLET) WHERE t.CHANNEL = 'WHOLESALE' AND m.DAY <> o.WANTED")),
                ("nobody gets less than they ordered while a full pack is free on the shelf", short_for_no_reason(conn, co))]
    if co.TAKES_BACK:
        too_much = " ".join(f"WHEN '{m}' THEN c.QTY > MAX(1, l.SENT * {high} / 100.0 + 0.5)" for m, (_days, _percent, (_low, high)) in co.TAKES_BACK.items())
        sent = "(SELECT SALESORDER, ORDERLINE, PART, MIN(DAY) DAY, -SUM(QTY) SENT FROM MOVES WHERE KIND = 'SHIPPED' GROUP BY 1, 2)"
        ask = dt.date.fromisoformat
        early = sum(ask(given) < calendar.on_or_after(ask(day) + dt.timedelta(days=co.TAKES_BACK[part][0])) for part, day, given in conn.execute(
            f"SELECT l.PART, l.DAY, k.DAY FROM CREDITS k JOIN CREDIT_LINES c USING (CREDIT) JOIN {sent} l ON l.SALESORDER = k.SALESORDER AND l.ORDERLINE = c.ORDERLINE"))
        out += [("a credit is for goods of a batch that order was sent, once, and for no more than a customer can lose",
                 one(f"SELECT (SELECT COUNT(*) FROM CREDITS k LEFT JOIN CREDIT_LINES c USING (CREDIT) LEFT JOIN {sent} l ON l.SALESORDER = k.SALESORDER AND l.ORDERLINE = c.ORDERLINE "
                     f"WHERE c.QTY IS NULL OR c.QTY <= 0 OR l.PART IS NULL OR CASE l.PART {too_much} ELSE 1 END OR c.QTY > (SELECT COALESCE(-SUM(m.QTY), 0) FROM MOVES m "
                     "WHERE m.KIND = 'SHIPPED' AND m.SALESORDER = k.SALESORDER AND m.ORDERLINE = c.ORDERLINE AND m.BATCH = c.BATCH)) "
                     "+ (SELECT COUNT(*) - COUNT(DISTINCT SALESORDER || '/' || ORDERLINE) FROM CREDITS JOIN CREDIT_LINES USING (CREDIT))")),
                ("a credit is given when the goods had their days on the customer's shelf, no sooner", early),
                ("a credit is taken off an invoice of the same customer that was sent and not paid yet",
                 one("SELECT COUNT(*) FROM CREDITS k JOIN ORDERS o USING (SALESORDER) LEFT JOIN INVOICES i ON i.INVOICE = k.OFF_INVOICE LEFT JOIN ORDERS x ON x.SALESORDER = i.SALESORDER "
                     "LEFT JOIN ENTRY_LINES a ON a.ENTRY = i.INVOICE AND a.ACCOUNT = '121000' LEFT JOIN ENTRIES z ON z.ENTRY = a.SETTLED_BY "
                     "WHERE x.CUSTOMER IS NOT o.CUSTOMER OR i.DAY > k.DAY OR z.DAY < k.DAY")),
                ("each credit is in the books at the price of its order: a cost to us, and less for the customer to pay on that invoice",
                 one("SELECT (SELECT COUNT(*) FROM (SELECT k.CREDIT, k.DAY, i.SALESORDER, ROUND(SUM(c.QTY * l.PRICE), 2) S FROM CREDITS k JOIN CREDIT_LINES c USING (CREDIT) "
                     "JOIN ORDER_LINES l ON l.SALESORDER = k.SALESORDER AND l.LINE = c.ORDERLINE JOIN INVOICES i ON i.INVOICE = k.OFF_INVOICE GROUP BY 1, 2, 3) x "
                     "LEFT JOIN ENTRIES e ON e.KIND = 'CREDIT' AND e.SOURCE = x.CREDIT LEFT JOIN ENTRY_LINES a ON a.ENTRY = e.ENTRY AND a.ACCOUNT = '410000' "
                     "LEFT JOIN ENTRY_LINES b ON b.ENTRY = e.ENTRY AND b.ACCOUNT = '121000' WHERE a.AMOUNT IS NULL OR b.AMOUNT IS NULL OR ABS(a.AMOUNT - x.S) > 0.004 "
                     "OR ABS(b.AMOUNT + x.S) > 0.004 OR b.SALESORDER <> x.SALESORDER OR e.DAY <> x.DAY) + (SELECT COUNT(*) FROM ENTRY_LINES WHERE ACCOUNT = '410000') - (SELECT COUNT(*) FROM CREDIT_LINES)"))]
    return out
