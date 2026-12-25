# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: proof that the pseudo-SAP app's files, links, screens and reports agree with its rows
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
"""The pseudo-SAP app against its source (no engine needed).

    python s4style_app_test.py                     the files, the links, the reports in SQLite
    python s4style_app_test.py <dottalkpp> <data>  also runs each report in the engine, over the
                                                   app's data copy (its data/ folder), and compares.
                                                   Use a new copy: your own edits are differences
"""
import csv
import json
import sqlite3
import subprocess
import sys
import tempfile
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BUNDLE = ROOT / "dottalkpp/data/systems/s4style_erp"
APP = BUNDLE / "app"
sys.path[:0] = [str(Path(__file__).resolve().parent), str(BUNDLE / "scripts")]
import author_sap  # noqa: E402
import s4style_oracle as oracle  # noqa: E402
from s4style_reports import REPORTS  # noqa: E402
from s4style_schema import ORDER, T, ddl  # noqa: E402

failures = 0


def check(ok, what):
    global failures
    print(("PASS " if ok else "FAIL ") + what)
    failures += 0 if ok else 1


run = subprocess.run([sys.executable, "-I", str(BUNDLE / "scripts/s4style_app.py"), "--check"], capture_output=True, text=True)
check(run.returncode == 0, "the generated files are current: " + (run.stdout + run.stderr).strip())

rows = {}
for name in ORDER:
    with (APP / f"feed/{name}.psv").open(encoding="utf-8", newline="") as f:
        rows[name] = [{k: None if v == r"\N" else v for k, v in r.items() if k != name + "_NO"} for r in csv.DictReader(f, delimiter="|")]

lost = []
for name in ORDER:
    schema = json.loads((APP / f"tables/{name}.schema.json").read_text(encoding="utf-8"))
    code = [tuple(r[f] for f in T[name]["pk"]) for r in rows[name]]
    if len(set(code)) != len(code) or any(None in c for c in code):
        lost.append(f"{name} repeats its key")
    for link in schema["relations"]:
        if link["enforce"] != "HARD":
            continue
        on = link["on"][0]
        known = {r[on["parent"]] for r in rows[link["parent_table"]]}
        gone = {r[on["child"]] for r in rows[name]} - known - {None}
        if gone:
            lost.append(f"{name}.{on['child']} is not in {link['parent_table']}: {sorted(gone)[:3]}")
check(not lost, f"{len(ORDER)} tables: no key repeats, and every checked link has its row {lost}")

author_sap.check()
idle = [f"{p} -> {c}" for p, c, f in author_sap.links() if not {r[f] for r in rows[p]} & ({r[f] for r in rows[c]} - {None})]
check(not idle, f"{len(author_sap.links())} master and child lists: each master has rows in each child {idle}")

db = sqlite3.connect(":memory:")
for name in ORDER:
    db.execute(ddl(name))
    db.executemany(f"INSERT INTO {name} VALUES ({','.join('?' * len(T[name]['cols']))})", [tuple(r.values()) for r in rows[name]])
answers = {}
for r in REPORTS:
    cur = db.execute(r["sql"])
    names = [d[0] for d in cur.description]
    answers[r["name"]] = cur.fetchall()
    check(names == [c[0] for c in r["cols"]] and answers[r["name"]], f"{r['name']}: its columns, {len(answers[r['name']])} rows")
check(abs(sum(a[-1] for a in answers["V_TRIAL_BAL"])) < 0.005, "the trial balance adds up to zero")

if len(sys.argv) > 2:
    cli, data = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
    lines = [f"SET PATH DBF {data / 'dbf'}", f"SET PATH INDEXES {data / 'dbf'}", f"SET PATH LMDB {data}", "SET TALK OFF"]
    lines += [f"USE {n} NOINDEX IN FREE" for n in ORDER]
    for r in REPORTS:
        lines += [f"ECHO =={r['name']}", "SQLSEL " + r["sql"].replace("SELECT ", "", 1)]
    lines.append("ECHO ==END")
    with tempfile.TemporaryDirectory() as tmp:
        script = Path(tmp) / "reports.dts"
        script.write_text("\n".join(lines) + "\n", encoding="utf-8")
        said = subprocess.run([str(cli), "--script", str(script)], cwd=ROOT / "dottalkpp/data", stdin=subprocess.DEVNULL,
                              capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=300)
    got = oracle.parse((said.stdout + said.stderr).splitlines())
    for r in REPORTS:
        want = Counter(tuple(oracle.norm(v) for v in row) for row in answers[r["name"]])
        have = got.get(r["name"], "it is not in the transcript")
        if isinstance(have, str):
            check(False, f"{r['name']}: the engine said: {have}")
            continue
        # The console's word for a LEFT JOIN with nothing on the right; the app shows a blank.
        have = Counter(tuple(".NULL." if v == "<UNMATCHED>" else oracle.norm(v) for v in row) for row in have)
        check(have == want, f"{r['name']}: the engine and SQLite give the same {sum(want.values())} rows "
                            f"{list((have - want))[:2]} {list((want - have))[:2]}")

print(f"{'FAIL' if failures else 'PASS'} s4style_app_test ({failures} failure(s))")
sys.exit(1 if failures else 0)
