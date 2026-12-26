#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: reports
# layer: tool
# owns: the AI cost log SYSAIPLAN / SYSAICOST -- adds readings, rebuilds the x64 tables, reads them back, renders the local page /AI/costs
# project: project.labtalk.ai_portal
# lane: AIF-189
# owner: member.derald
# status: candidate
# entry: python tools/reports/ai_costs.py --help
# invoked_by: manual, tools/reports/serve_dynamic_reports.py
"""ai_costs.py -- what each AI costs and how much of its allowance is used.

    python tools/reports/ai_costs.py add --ai grok --item "whole account" \
        --amount 12.5 --unit pct_used --period week --source "usage report"
    python tools/reports/ai_costs.py plan --ai grok --name "Example plan" --usd 10
    python tools/reports/ai_costs.py show | rebuild | check

Two append-only log CSVs in dottalkpp/data/metadata/reports hold the rows, and
SYSAICOST_SEED_v1.dts builds the x64 tables from them. That folder is gitignored:
plans and prices are the owner's and never go into git, a public report or the
website. The page is http://localhost:3000/AI/costs, on this computer only.
Fields and units: docs/datadict/AI_COST_LOG_V1.md.

`add` and `plan` rebuild the tables afterwards; --no-rebuild skips that. Exit 1 is
a refused value or a table that differs, exit 2 an engine run that could not be read.

The ledger code is the house queue's (tools/git/queue_core.py).
"""
from __future__ import annotations

import argparse
import datetime as dt
import importlib.util
import re
import sys
from html import escape
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]


def _load(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod          # dataclasses look their module up here
    spec.loader.exec_module(mod)
    return mod


pa = sys.modules.get("prior_art") or _load("prior_art", ROOT / "tools" / "registries" / "prior_art.py")
qc = pa.qc

PLAN, COST = "SYSAIPLAN", "SYSAICOST"
SEED_REL = pa.SCRIPTS_REL / "SYSAICOST_SEED_v1.dts"
LAYOUT = pa.layout(ROOT / SEED_REL)
MONEY = {"USD_MONTH", "AMOUNT"}
UNITS = {
    "pct_used": "% of the allowance",
    "pct_of_use": "% of what was used",
    "tokens_in": "input tokens",
    "tokens_ctx": "tokens of context",
    "credits": "credits",
    "usd": "US dollars",
}
PERIODS = {"week": "a week", "5h": "a 5-hour window", "month": "a month", "day": "a day",
           "run": "one run", "": ""}
QUALITY = ("measured", "estimate")


class CostLedger(qc.Ledger):
    def norm(self, rows, cols):
        """Amounts have decimals; the queue's norm compares whole numbers."""
        num = lambda v: "" if v.strip() in ("", "NULL", ".NULL.") else f"{float(v):.2f}"
        return super().norm([{**r, **{c: num(r[c] or "") for c in MONEY & set(cols)}} for r in rows], cols)


LEDGER = CostLedger(name="ai_costs", seed_rel=SEED_REL, import_tag="SYSAI", dates={"ON_DATE", "RENEWS"},
                    tables=tuple((t, f"{t}_LOG_v1.csv", [f for f, _, _ in LAYOUT[t]]) for t in (PLAN, COST)))


def refusals(table: str, row: dict) -> list[str]:
    """Why this row cannot go in the log. IMPORT would cut a wide value without a warning."""
    bad = []
    for f, typ, width in LAYOUT[table]:
        v = row[f]
        if typ != "D" and len(v) > width:
            bad.append(f"{f} has {len(v)} characters, the field holds {width}")
        if "|" in v or "\n" in v or not v.isascii():
            bad.append(f"{f} must be one line of ASCII without '|'")
        if f in MONEY and v and not re.fullmatch(r"\d+\.\d\d", v):
            bad.append(f"{f} {v!r} is not a number with at most two decimals")
        if typ == "D" and (v or f == "ON_DATE"):
            try:
                dt.datetime.strptime(v, "%Y%m%d")
            except ValueError:
                bad.append(f"{f} {v!r} is not YYYYMMDD")
    if not re.fullmatch(r"[a-z0-9_]+", row["AI"]):
        bad.append(f"AI {row['AI']!r} must be a lower-case name such as grok")
    if table == PLAN:
        bad += [] if row["PLAN"] else ["PLAN is blank"]
        return bad
    if not row["AMOUNT"]:
        bad.append("AMOUNT is blank")
    if row["AT_TIME"] and not re.fullmatch(r"([01]\d|2[0-3]):[0-5]\d", row["AT_TIME"]):
        bad.append(f"AT_TIME {row['AT_TIME']!r} is not HH:MM")
    if row["RESETS"]:
        try:
            dt.datetime.strptime(row["RESETS"], "%Y-%m-%d %H:%M")
        except ValueError:
            bad.append(f"RESETS {row['RESETS']!r} is not YYYY-MM-DD HH:MM")
    bad += [f"{f} {row[f]!r} is not one of {sorted(allowed)}"
            for f, allowed in (("UNIT", UNITS), ("PERIOD", PERIODS), ("QUALITY", QUALITY)) if row[f] not in allowed]
    return bad


def money(text: str) -> str:
    """'2.8' -> '2.80'. Anything it cannot keep exactly is left for refusals() to name."""
    text = text.strip().replace(",", "")
    whole, _, part = text.partition(".")
    return f"{whole}.{part:0<2}" if whole.isdigit() and re.fullmatch(r"\d{0,2}", part) else text


def append(root: Path, table: str, row: dict) -> dict:
    """Write one row, giving a reading its id. Raises ValueError with every reason."""
    name = f"{table}_LOG_v1.csv"
    LEDGER.ensure_csvs(root)
    with LEDGER.lock(root):
        if table == COST:
            day = f"ai.{row['ON_DATE']}."
            used = [int(r["READ_ID"][len(day):]) for r in LEDGER.read(root, name) if r["READ_ID"].startswith(day)]
            row = {"READ_ID": f"{day}{max(used, default=0) + 1:03d}", **row}
        if bad := refusals(table, row):
            raise ValueError("; ".join(bad))
        LEDGER.append(root, name, [row])
    return row


# ---------------------------------------------------------------- the page

def newest(rows: list[dict], key) -> list[dict]:
    """The last row for each key. Readings sort by day and time; a tie keeps the later line."""
    last = {}
    for r in sorted(rows, key=lambda r: (r["ON_DATE"], r.get("AT_TIME", ""))):
        last[key(r)] = r
    return list(last.values())


def table_rows(root: Path, table: str) -> list[dict] | None:
    """The rows of the x64 table, or None when it has not been built."""
    path = root / qc.REPORTS_REL / f"{table}.dbf"
    if not path.is_file():
        return None
    if str(ROOT / "tools" / "dbf") not in sys.path:
        sys.path.insert(0, str(ROOT / "tools" / "dbf"))
    import crud
    return crud._read_dbf_pure(path, False, False)[1]


def day(value: str) -> str:
    v = value.replace("-", "")
    return f"{v[:4]}-{v[4:6]}-{v[6:8]}" if len(v) == 8 else value


def amount(r: dict) -> str:
    n = f"{float(r['AMOUNT']):,.2f}".rstrip("0").rstrip(".")
    about = "about " if r["QUALITY"] == "estimate" else ""
    if r["UNIT"].startswith("pct_"):
        return f"{about}{n}{UNITS[r['UNIT']]}"
    return f"{about}${n}" if r["UNIT"] == "usd" else f"{about}{n} {UNITS.get(r['UNIT'], r['UNIT'])}"


STYLE = """<style>
.costs table{border-collapse:collapse;width:100%;margin:.5rem 0 1.5rem}
.costs th,.costs td{text-align:left;vertical-align:top;padding:.45rem .7rem .45rem 0;border-bottom:1px solid var(--border)}
.costs th{color:var(--muted);font-weight:600;font-size:.86rem}
.costs .n{text-align:right;padding-right:1.6rem;white-space:nowrap;font-variant-numeric:tabular-nums}
.costs .scroll{overflow-x:auto}.costs .dim{color:var(--muted)}.costs .warn{color:var(--orange)}
.costs .meter{height:.6rem;border-radius:.3rem;background:var(--border);overflow:hidden;min-width:8rem;margin-top:.4rem}
.costs .meter i{display:block;height:100%;background:var(--brand)}
.costs pre{background:var(--card);border:1px solid var(--border);border-radius:.5rem;padding:.8rem;overflow-x:auto}
</style>"""


def _table(head: list[tuple[str, str]], rows: list[list[str]]) -> str:
    cell = lambda tag, cls, v: f"<{tag}{f' class={cls}' if cls else ''}>{v}</{tag}>"
    return ('<div class="scroll"><table><thead><tr>' + "".join(cell("th", c, h) for h, c in head)
            + "</tr></thead><tbody>"
            + "".join("<tr>" + "".join(cell("td", c, v) for (_, c), v in zip(head, r)) + "</tr>" for r in rows)
            + "</tbody></table></div>")


def render(root: Path) -> str:
    """The page body, read from the x64 tables at request time."""
    plans, costs = table_rows(root, PLAN), table_rows(root, COST)
    out = [STYLE, '<div class="costs"><h1>AI costs</h1>',
           '<p class="dim">Private: this page is only on this computer. Dates and times are Pacific.</p>']
    howto = ("<h2>Add a reading</h2><pre>cd D:\\code\\ccode\n"
             "$py12 = '.\\.venv312\\Scripts\\python.exe'\n"
             "&amp; $py12 .\\tools\\reports\\ai_costs.py add --ai grok --item 'whole account' "
             "--amount 12.5 --unit pct_used --period week --source 'usage report'\n"
             "&amp; $py12 .\\tools\\reports\\ai_costs.py plan --ai grok --name 'Example plan' --usd 10</pre></div>")
    if plans is None or costs is None:
        return "".join(out) + "<p>No readings yet: the tables SYSAIPLAN and SYSAICOST have not been built.</p>" + howto
    for table, rows in ((PLAN, plans), (COST, costs)):
        csv_path = root / qc.REPORTS_REL / f"{table}_LOG_v1.csv"
        logged = len(LEDGER.read(root, csv_path.name)) if csv_path.is_file() else 0
        if logged != len(rows):
            out.append(f'<p class="warn">{table} has {len(rows)} rows and its log has {logged}. '
                       "Run <code>ai_costs.py rebuild</code>.</p>")

    out.append("<h2>Allowance used, newest reading</h2>")
    used = newest([r for r in costs if r["UNIT"] == "pct_used" and r["ITEM"] == "whole account"],
                  lambda r: (r["AI"], r["PERIOD"]))
    out.append(_table(
        [("AI", ""), ("Used", ""), ("Of", ""), ("Resets", ""), ("Read", "")],
        [[escape(r["AI"]), f'{escape(amount(r))}<div class="meter"><i style="width:{min(float(r["AMOUNT"]), 100):g}%">'
          "</i></div>", escape(PERIODS.get(r["PERIOD"], r["PERIOD"])), escape(r["RESETS"]),
          escape(f"{day(r['ON_DATE'])} {r['AT_TIME']}")]
         for r in sorted(used, key=lambda r: -float(r["AMOUNT"]))]) if used else "<p>None recorded.</p>")

    out.append("<h2>Plans</h2>")
    current = sorted(newest(plans, lambda r: r["AI"]), key=lambda r: -float(r["USD_MONTH"] or -1))
    priced = [float(r["USD_MONTH"]) for r in current if r["USD_MONTH"]]
    unknown = len(current) - len(priced)
    if current:
        out.append(f"<p><b>${sum(priced):,.2f} a month</b>, known prices only"
                   + (f'; <span class="warn">price not known for {unknown}</span>' if unknown else "") + ".</p>")
        out.append(_table([("AI", ""), ("Plan", ""), ("US$ a month", "n"), ("Renews", ""), ("Access", ""), ("As of", ""), ("Note", "")],
                          [[escape(r["AI"]), escape(r["PLAN"]),
                            f"{float(r['USD_MONTH']):,.2f}" if r["USD_MONTH"] else "not known",
                            day(r["RENEWS"]), escape(r["ACCESS"]), day(r["ON_DATE"]), escape(r["NOTE"])] for r in current]))
    else:
        out.append("<p>None recorded.</p>")

    out.append(f"<h2>All readings ({len(costs)})</h2>")
    newest_first = sorted(costs, key=lambda r: (r["ON_DATE"], r["AT_TIME"], r["READ_ID"]), reverse=True)
    out.append(_table([("Read", ""), ("AI", ""), ("What", ""), ("Amount", "n"), ("Per", ""), ("Source and note", "")],
                      [[escape(f"{day(r['ON_DATE'])} {r['AT_TIME']}"), escape(r["AI"]), escape(r["ITEM"]),
                        escape(amount(r)), escape(PERIODS.get(r["PERIOD"], r["PERIOD"])),
                        escape(r["SOURCE"]) + (f'<div class="dim">{escape(r["NOTE"])}</div>' if r["NOTE"] else "")]
                       for r in newest_first]) if costs else "<p>None recorded.</p>")
    return "".join(out) + howto


# ------------------------------------------------------------------- command

def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", type=Path, default=ROOT)
    ap.add_argument("--exe", help=f"the engine (default {qc.DEFAULT_EXE})")
    sub = ap.add_subparsers(dest="mode", required=True)
    now = dt.datetime.now()
    add = sub.add_parser("add", help="one reading of what an AI used")
    add.add_argument("--ai", required=True)
    add.add_argument("--item", required=True, help="'whole account', or the routine or chat it belongs to")
    add.add_argument("--amount", required=True, help="at most two decimals")
    add.add_argument("--unit", required=True, choices=list(UNITS))
    add.add_argument("--period", default="", choices=list(PERIODS))
    add.add_argument("--resets", default="", help="YYYY-MM-DD HH:MM, Pacific")
    add.add_argument("--time", help="HH:MM, Pacific; now when --date is not given")
    add.add_argument("--estimate", action="store_true", help="worked out, not read off a report")
    plan = sub.add_parser("plan", help="an AI's plan and price, when learned or changed")
    plan.add_argument("--ai", required=True)
    plan.add_argument("--name", required=True)
    plan.add_argument("--usd", default="", help="US dollars a month; leave out when not known")
    plan.add_argument("--renews", default="", help="YYYYMMDD")
    plan.add_argument("--access", default="", help="what it can reach, and whether it can change things there")
    for p in (add, plan):
        p.add_argument("--date", help="YYYYMMDD, default today")
        p.add_argument("--source", default="owner")
        p.add_argument("--note", default="")
        p.add_argument("--no-rebuild", action="store_true")
    for name, text in (("show", "print the log"), ("rebuild", "build the tables from the log"),
                       ("check", "compare the tables with the log")):
        sub.add_parser(name, help=text)
    a = ap.parse_args(argv)
    root = a.root.resolve()
    exe = qc.resolve_exe(root, a.exe)

    if a.mode in ("add", "plan"):
        row = {"ON_DATE": a.date or now.strftime("%Y%m%d"), "AI": a.ai, "SOURCE": a.source, "NOTE": a.note}
        if a.mode == "plan":
            row |= {"PLAN": a.name, "USD_MONTH": money(a.usd), "RENEWS": a.renews, "ACCESS": a.access}
        else:
            row |= {"AT_TIME": a.time or ("" if a.date else now.strftime("%H:%M")), "ITEM": a.item,
                    "AMOUNT": money(a.amount), "UNIT": a.unit, "PERIOD": a.period, "RESETS": a.resets,
                    "QUALITY": "estimate" if a.estimate else "measured"}
        try:
            row = append(root, PLAN if a.mode == "plan" else COST, row)
        except ValueError as exc:
            print(f"ai_costs: refused: {exc}")
            return 1
        print(f"ai_costs: logged {row.get('READ_ID') or row['AI'] + ' plan'}")
        if a.no_rebuild:
            return 0
    if a.mode == "show":
        LEDGER.ensure_csvs(root)
        for table, name, cols in LEDGER.tables:
            print(f"{table}\n{qc.render_text(cols, [[r[c] for c in cols] for r in LEDGER.read(root, name)])}\n")
        return 0
    if a.mode == "check":
        if not exe.is_file():
            print(f"ai_costs: no engine at {exe}")
            return 2
        rc, errs = LEDGER.check(root, exe)
        for e in errs or ["the tables match the log"]:
            print(f"ai_costs: {e}")
        return rc
    rc, msg = LEDGER.rebuild(root, exe)
    print(f"ai_costs: {msg}")
    return rc


if __name__ == "__main__":
    sys.exit(main())
