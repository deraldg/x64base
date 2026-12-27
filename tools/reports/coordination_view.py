#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: reports
# layer: tool
# owns: the local page /AI/coordination -- the dev queue, PR queue, daily checks, hand-offs and lane claims on one page
# project: project.ai_friendly
# lane: AIF-213
# owner: member.derald
# status: candidate
# entry: python tools/reports/coordination_view.py [--check]
# invoked_by: manual, tools/reports/serve_dynamic_reports.py
"""coordination_view.py -- what is next, and what is stuck.

Read-only, offline and private (R155, ruling 213.4). It keeps no copy of anything:
each section reads the file its own tool already writes, through that tool's own
code, and says how old that file is. The feeds are registered as
feed.coordination.* in labtalk/registries/portal_feeds.yaml.

A source that is missing or unreadable costs its own section only.
"""
from __future__ import annotations

import datetime as dt
import importlib.util
import re
import struct
import sys
from collections import Counter
from html import escape
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
NEXT_SHOWN = 12


def _load(name: str, rel: str):
    if name in sys.modules:
        return sys.modules[name]
    for folder in (str((ROOT / rel).parent), str(ROOT / "tools" / "dbf")):
        if folder not in sys.path:
            sys.path.append(folder)
    spec = importlib.util.spec_from_file_location(name, ROOT / rel)
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod          # dataclasses look their module up here
    try:
        spec.loader.exec_module(mod)
    except BaseException:
        del sys.modules[name]
        raise
    return mod


def _rows(path: Path, raw: tuple = ()) -> list[dict]:
    return _load("crud", "tools/dbf/crud.py")._read_dbf_pure(path, False, False, raw)[1]


# ------------------------------------------------------------------- values

def local(t: dt.datetime) -> str:
    return t.astimezone().strftime("%Y-%m-%d %H:%M")


def file_time(path: Path) -> str:
    return local(dt.datetime.fromtimestamp(path.stat().st_mtime, dt.timezone.utc))


def x64_time(raw: bytes) -> dt.datetime | None:
    """An x64 DateTime slot: Julian day and milliseconds, both 32-bit little-endian, in UTC here."""
    day, ms = struct.unpack("<iI", raw)
    if day <= 0:
        return None
    return dt.datetime.fromordinal(day - 1721425).replace(tzinfo=dt.timezone.utc) + dt.timedelta(milliseconds=ms)


def memo_texts(path: Path) -> dict[int, str]:
    reader = _load("dtxread", "tools/memo/dtxread.py")
    out = {}
    for rec, f in reader.objects(path):
        if rec["state"] == 1:
            f.seek(rec["payload_at"])
            out[rec["object_id"]] = f.read(rec["payload_bytes"]).decode("utf-8", "replace")
    return out


def short(text: str, width: int = 220) -> str:
    text = " ".join(text.split())
    return text if len(text) <= width else text[:width].rsplit(" ", 1)[0] + " ..."


# --------------------------------------------------------------------- html

STYLE = """<style>
.coord table{border-collapse:collapse;width:100%;margin:.5rem 0 1.2rem}
.coord th,.coord td{text-align:left;vertical-align:top;padding:.45rem .9rem .45rem 0;border-bottom:1px solid var(--border)}
.coord th{color:var(--muted);font-weight:600;font-size:.86rem}
.coord td.k{white-space:nowrap}.coord .scroll{overflow-x:auto}.coord .dim{color:var(--muted)}
.coord .asof{color:var(--muted);font-size:.86rem;margin:.1rem 0 .4rem}
.coord .FAIL,.coord .BLOCKED,.coord .bad{color:var(--red);font-weight:600}.coord .REVIEW,.coord .WAIT{color:var(--orange)}
.coord .OK,.coord .READY{color:var(--green)}
.coord .sum{list-style:none;padding:0;margin:1rem 0 1.6rem}.coord .sum li{padding:.2rem 0}
.coord p,.coord li,.coord td{overflow-wrap:anywhere}.coord td.k{overflow-wrap:normal}
@media(max-width:600px){.coord td.k{white-space:normal}.coord td,.coord th{padding-right:.5rem;font-size:.9rem}}
.coord h2{margin-top:1.8rem}
</style>"""


def _table(head: list[str], rows: list[list[str]], keys: int = 1) -> str:
    """rows hold finished HTML; the first `keys` columns do not wrap."""
    cell = lambda n, v: f'<td class="k">{v}</td>' if n < keys else f"<td>{v}</td>"
    return ('<div class="scroll"><table><thead><tr>' + "".join(f"<th>{escape(h)}</th>" for h in head)
            + "</tr></thead><tbody>"
            + "".join("<tr>" + "".join(cell(n, v) for n, v in enumerate(r)) + "</tr>" for r in rows)
            + "</tbody></table></div>")


def state(word: str) -> str:
    return f'<span class="{escape(word)}">{escape(word)}</span>'


def counted(n: int, one: str, many: str = "") -> str:
    return f"{n} {one if n == 1 else many or one + 's'}"


# ----------------------------------------------------------------- sections
# Each returns (summary line, body). Both are HTML.

def rulings_and_queue(root: Path, now: dt.datetime) -> tuple[str, str]:
    dq = _load("dev_queue", "tools/git/dev_queue.py")
    csv_path = root / dq.CSV_REL
    placed, _gone = dq.order_queue(dq.read_items(csv_path), dq.read_open_items(root / dq.OPEN_ITEMS_REL),
                                   now.astimezone().date())
    title = lambda i: escape(short(i.title)) + (f'<div class="dim">{escape(i.lane)}</div>' if i.lane and i.lane != i.item else "")
    asked = [i for i in placed if i.state == "BLOCKED" and any("needs owner ruling" in w for w in i.why)]
    items = [i for i in placed if not i.is_open_item]
    n = Counter(i.state for i in items)
    out = ['<h2 id="rulings">Waiting for a ruling</h2>',
           _table(["Item", "What", "Ruling needed"],
                  [[escape(i.item), title(i), escape(short(i.needs_ruling)) or
                    '<span class="dim">see the item in OPEN_ITEMS.md</span>'] for i in asked])
           if asked else "<p>Nothing is waiting for a ruling.</p>",
           '<h2 id="queue">Dev queue</h2>',
           f'<p class="asof">Worked out now from the queue file, last changed {file_time(csv_path)}. '
           "Pull requests are not looked up here.</p>",
           "<p>" + ", ".join(f"{state(s)} {n[s]}" for s in ("DOING", "READY", "WAIT", "BLOCKED", "PARKED") if n[s]) + "</p>"]
    doing = [i for i in items if i.state == "DOING"]
    ready = [i for i in items if i.state == "READY"][:NEXT_SHOWN]
    for head, rows in ((f"In progress ({len(doing)})", doing), (f"Next up ({len(ready)} of {n['READY']} ready)", ready)):
        if rows:
            out += [f"<h3>{head}</h3>", _table(["Item", "Priority", "Who", "What"],
                    [[escape(i.item), escape(i.priority), escape(i.owner) or '<span class="dim">nobody yet</span>', title(i)]
                     for i in rows], 3)]
    return (f'<a href="#rulings">{counted(len(asked), "item")} waiting for a ruling</a>; '
            f'<a href="#queue">{n["DOING"]} in progress, {n["READY"]} ready to start</a>'), "".join(out)


def pull_requests(root: Path, now: dt.datetime) -> tuple[str, str]:
    folder = root / "dottalkpp" / "data" / "metadata" / "reports"
    runs = [r for r in _rows(folder / "SYSQRUN.dbf") if r["QUEUE"] == "pr"]
    if not runs:
        raise ValueError("no pull-request run is recorded yet")
    last = max(runs, key=lambda r: r["RUN_ID"])
    rows = sorted((r for r in _rows(folder / "SYSQITEM.dbf") if r["RUN_ID"] == last["RUN_ID"]), key=lambda r: int(r["POS"]))
    when = local(dt.datetime.fromisoformat(last["RUN_TS"]))
    link = lambda r: (f'<a href="https://github.com/{escape(last["REPO"])}/pull/{r["ITEM"][1:]}">{escape(r["ITEM"])}</a>'
                      if last["REPO"] and re.fullmatch(r"#\d+", r["ITEM"]) else escape(r["ITEM"]))
    body = ('<h2 id="prs">Pull requests</h2>'
            f'<p class="asof">As recorded {when}. Newer ones are not shown until the queue runs again '
            "(<code>.\\PR-Queue.ps1</code>).</p>"
            + (_table(["PR", "State", "What", "Why"],
                      [[link(r), state(r["STATE"]), escape(r["TITLE"]), escape(r["WHY"])] for r in rows], 2)
               if rows else "<p>None were open.</p>"))
    return f'<a href="#prs">{counted(len(rows), "pull request")} open</a> as of {when}', body


def checks(root: Path, now: dt.datetime) -> tuple[str, str]:
    rp = _load("run_passes", "tools/passes/run_passes.py")
    catalog = rp.read_catalog(root / "tools" / "passes" / "passes.csv")
    folder = root / rp.DATA_REL / rp.PASSES_DIR
    newest: dict[str, tuple[dt.datetime, dict]] = {}
    for r in _rows(folder / "SYSPASSRUN.dbf", ("STARTED", "ENDED", "SUMMARY")):
        when = x64_time(r["STARTED"])
        if when and (r["PASS_ID"] not in newest or when >= newest[r["PASS_ID"]][0]):
            newest[r["PASS_ID"]] = (when, r)
    active = [p for p in catalog if p["STATUS"] == "active" and p["TIER"] != "SERVICE"]
    planned = [p for p in catalog if p["STATUS"] == "proposed"]
    rank = {"FAIL": 0, "REVIEW": 1, "": 2, "OK": 3}
    rows = []
    for p in active:
        when, r = newest.get(p["PASS_ID"], (None, {"VERDICT": ""}))
        rows.append((rank.get(r["VERDICT"], 1), p["PASS_ID"],
                     [state(r["VERDICT"]) if when else '<span class="dim">no run</span>',
                      local(when) if when else "", escape(p["TITLE"]) + f'<div class="dim">{escape(p["PASS_ID"])}</div>',
                      escape(p["CADENCE"])]))
    rows.sort(key=lambda x: x[:2])
    out = ['<h2 id="checks">Checks</h2>', f'<p class="asof">Results last saved {file_time(folder / "SYSPASSRUN.dbf")}.</p>']

    # A run that could not save its results leaves them only in its log.
    stopped = ""
    logs = sorted((folder / "logs").glob("run_*.log"))
    if logs:
        tail = logs[-1].read_text(encoding="utf-8", errors="replace").strip().splitlines()[-1:]
        if tail and tail[0].startswith("passes: ERROR"):
            stopped = "the newest daily run did not save its results"
            out.append(f'<p class="bad">The newest daily run ({file_time(logs[-1])}) did not save its results, '
                       f'so the rows below may be older than it.</p><p class="dim">{escape(short(tail[0], 320))}</p>')
    out.append(_table(["Result", "Last run", "Check", "How often"], [r for _, _, r in rows], 2))

    memo = memo_texts(folder / "SYSPASSFIND.dtx") if (folder / "SYSPASSFIND.dtx").is_file() else {}
    finds, waiting = [], 0
    for f in _rows(folder / "SYSPASSFIND.dbf", ("FIRST_SEEN", "LAST_SEEN", "TEXT")) if (folder / "SYSPASSFIND.dbf").is_file() else []:
        waiting += f["STATE"] == "oi-due" and f["SEVERITY"] != "FAIL"
        if f["STATE"] == "open" or (f["STATE"] != "closed" and f["SEVERITY"] == "FAIL"):
            first = x64_time(f["FIRST_SEEN"])
            text = memo.get(int.from_bytes(f["TEXT"], "little")) or f["FIND_KEY"]
            finds.append((rank.get(f["SEVERITY"], 1), f["PASS_ID"], [state(f["SEVERITY"]), first.astimezone().date().isoformat() if first else "",
                          escape(short(text)) + f'<div class="dim">{escape(f["PASS_ID"])}</div>']))
    finds.sort(key=lambda x: x[:2])
    out.append(f"<h3>Open findings ({len(finds)})</h3>")
    out.append(_table(["Level", "Since", "Finding"], [r for _, _, r in finds], 2) if finds else "<p>None.</p>")
    if waiting:
        out.append(f'<p class="dim">{counted(waiting, "older finding")} not listed: seen {rp.OI_AFTER_RUNS} runs or more and '
                   "never failing. <code>run_passes.py status</code> lists them.</p>")
    if planned:
        out.append(f"<h3>Planned, not built ({len(planned)})</h3>"
                   + _table(["Check", "What it would do"], [[escape(p["PASS_ID"]), escape(p["TITLE"])] for p in planned]))
    n = Counter(newest[p["PASS_ID"]][1]["VERDICT"] for p in active if p["PASS_ID"] in newest)
    return (f'<a href="#checks">{counted(n["FAIL"], "check")} failing, {n["REVIEW"]} to look at</a>'
            + (f'; <span class="bad">{stopped}</span>' if stopped else "")), "".join(out)


def handoffs(root: Path, now: dt.datetime) -> tuple[str, str]:
    hs = _load("handoff_status", "tools/bbs/handoff_status.py")
    log = root / "dottalkpp" / "data" / "tmp" / "coordination" / "handoff_status_engine.log"
    got = hs.parse(log.read_text(encoding="utf-8", errors="replace"))
    if not (got["threads"] and got["members"] and got["boards"]):
        raise ValueError(f"{log.name} holds no message board tables")
    rows = [r for r in hs.build(got, 24.0, "board.worklog", now.timestamp()) if r["STATE"] not in hs.RESOLVED]
    rows.sort(key=lambda r: -int(r["AGE_H"]))
    who = lambda m: escape(m.replace(",", ", ")) or '<span class="dim">not named</span>'
    body = ('<h2 id="handoffs">Hand-offs with no answer</h2>'
            f'<p class="asof">Read from the message board {file_time(log)}.</p>'
            + (_table(["Post", "Days", "To", "From", "Subject"],
                      [["#" + escape(r["ROOTPOST"]), str(int(r["AGE_H"]) // 24), who(r["TO"]), who(r["FROM"]),
                        escape(short(r["SUBJECT"]))] for r in rows], 2) if rows else "<p>Every hand-off has an answer.</p>"))
    oldest = f", the oldest {counted(int(rows[0]['AGE_H']) // 24, 'day')} old" if rows else ""
    return f'<a href="#handoffs">{counted(len(rows), "hand-off")} with no answer</a>{oldest}', body


def claims(root: Path, now: dt.datetime) -> tuple[str, str]:
    ca = _load("claims_audit", "tools/passes/claims_audit.py")
    finds = ca.claim_findings(root, now, {"claim_review": 0})
    total = len(list((root / "coordination" / "aif").glob("AIF-*.claim")))
    body = ('<h2 id="claims">Lane claims</h2><p class="asof">Worked out now.</p>'
            f"<p>{counted(total, 'lane number')} claimed.</p>"
            + (_table(["Claimed with no intake row"], [[escape(f["text"])] for f in finds], 0)
               if finds else "<p>Every claim has its intake row.</p>"))
    return f'<a href="#claims">{counted(len(finds), "claim")} with no intake row</a>', body


SECTIONS = (("Dev queue", rulings_and_queue), ("Pull requests", pull_requests), ("Checks", checks),
            ("Hand-offs", handoffs), ("Lane claims", claims))


def render(root: Path, now: dt.datetime | None = None) -> str:
    now = now or dt.datetime.now(dt.timezone.utc)
    summary, bodies = [], []
    for name, section in SECTIONS:
        try:
            line, body = section(root, now)
        except Exception as exc:         # one unreadable source must not take the page down
            line = f'<span class="bad">{name}: not available</span>'
            body = f'<h2>{name}</h2><p class="bad">Not available: {escape(f"{type(exc).__name__}: {exc}")}</p>'
        summary.append(f"<li>{line}</li>")
        bodies.append(body)
    return (STYLE + '<div class="coord"><h1>Coordination</h1>'
            '<p class="dim">Private: this page is only on this computer. Read-only. '
            f"Times are this computer's. Page made {local(now)}.</p>"
            '<ul class="sum">' + "".join(summary) + "</ul>" + "".join(bodies) + "</div>")


def main(argv: list[str]) -> int:
    """Print the page; with --check, name each section and exit 1 if one could not be read."""
    if argv == ["--check"]:
        now, bad = dt.datetime.now(dt.timezone.utc), 0
        for name, section in SECTIONS:
            try:
                section(ROOT, now)
                print(f"{name}: read")
            except Exception as exc:
                bad += 1
                print(f"{name}: not available ({type(exc).__name__}: {exc})")
        return 1 if bad else 0
    import site_theme
    sys.stdout.reconfigure(encoding="utf-8")
    sys.stdout.write(site_theme.page("Coordination", render(ROOT)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
