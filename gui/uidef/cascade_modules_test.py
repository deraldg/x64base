#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: proof that Cascade V2's files are the ones its generator writes, and that its tables hold V1's rows, the sample rows and empty stubs
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
"""Cascade V2 (systems/cascade_erp/v2), without a window.

    python cascade_modules_test.py               the files are what generate_modules.py writes (1 second)
    python cascade_modules_test.py <dottalkpp>   also builds the app's tables in a temporary folder: every V1 table has
                                                 V1's values, every other table is empty or has its sample rows, and takes a row, and the books
                                                 pass GLCHECK() of cascade_erp_gl.dts
Nothing is written in the tree.
"""
import csv
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "dottalkpp/data"
ERP = DATA / "systems/cascade_erp"
sys.path.insert(0, str(ROOT / "tools/cascade_erp"))
import generate_modules as g  # noqa: E402

failures = 0


def check(ok, what, wrong=""):
    global failures
    print(("PASS " if ok else "FAIL ") + what + ("" if ok or not wrong else f"\n     {wrong}"))
    failures += 0 if ok else 1


def run(engine, script, lines):
    script.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return subprocess.run([engine, "--script", str(script)], cwd=DATA, stdin=subprocess.DEVNULL, capture_output=True,
                          text=True, encoding="utf-8", errors="replace", timeout=120).stdout


def value(s):
    """48, 48.0 and 48.000000 are one value."""
    try:
        return float(s)
    except ValueError:
        return s.strip()


def rows(path):
    with open(path, encoding="utf-8", newline="") as f:
        return [[value(c) for c in r] for r in csv.reader(f)]


differ = [n for n, text in g.files().items() if not (g.V2 / n).exists() or (g.V2 / n).read_text(encoding="utf-8") != text]
check(not differ, "every file of V2 is what the generator writes", ", ".join(differ[:5]))
bad = [f"{t}.{n}" for t in g.STUB for n, _k, _p in g.fields_of(t) if len(n) > 20]
check(not bad, "no field name of a stub is longer than 20 letters", ", ".join(bad))

if len(sys.argv) > 1:
    engine = str(Path(sys.argv[1]).resolve())
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        dbf = tmp / "data/dbf"
        for d in (dbf, tmp / "data/schemas", tmp / "v1", tmp / "v2"):
            d.mkdir(parents=True)
        at = [f"SET PATH DBF {dbf.as_posix()}", f"SET PATH INDEXES {dbf.as_posix()}", f"SET PATH LMDB {(tmp / 'data').as_posix()}", f"SET PATH TMP {dbf.as_posix()}"]
        run(engine, tmp / "build.dts", at + ["DOTSCRIPT systems/cascade_erp/v2/tables/cascade_v2_tables.dts"])
        old = sorted(p.stem for p in (ERP / "dbf").glob("*.dbf"))
        stubs = [f"CASCADE_{t}" for t in g.STUB]
        every = sorted({*old, *stubs, *(p.name.partition(".")[0] for p in (g.V2 / "tables").glob("*.schema.json"))})     # the list of modules and the reports' tables too
        gone = [t for t in every if not (dbf / f"{t}.dbf").exists()]
        check(not gone, f"{len(every)} tables are built", ", ".join(gone[:5]))

        def export(name, path, tables):
            lines = [f"SET PATH DBF {path}"]
            for t in tables:
                lines += [f"USE {t} NOINDEX", f"EXPORT {t} TO {(tmp / name / t).as_posix()}.csv", "CLOSE ALL"]
            run(engine, tmp / f"{name}.dts", lines)
        export("v1", "systems/cascade_erp/dbf", old)
        export("v2", dbf.as_posix(), old)
        more = {t: [[value(str(c)) for c in r] for r in g.MORE.get(t.removeprefix("CASCADE_"), ())] for t in old}

        def put_right(t):
            """V1's rows, with the few values V2 says it puts right."""
            out, now = rows(tmp / "v1" / f"{t}.csv"), g.PUT_RIGHT.get(t.removeprefix("CASCADE_"), {})
            for r in out[1:]:
                for f, v in now.get(int(r[0]) if isinstance(r[0], float) else 0, {}).items():
                    r[out[0].index(f)] = value(str(v))
            return out
        def without(t):
            """V2's rows without the fields V2 adds to V1's tables, which come last."""
            n = len(g.fields_of(t.removeprefix("CASCADE_"))) if t.removeprefix("CASCADE_") in g.ADDED else 0
            return [r[:len(r) - n] for r in rows(tmp / "v2" / f"{t}.csv")]
        wrong = [t for t in old if put_right(t) + more[t] != without(t)]
        check(len(old) == 43 and not wrong, f"{len(old)} tables and reports of V1 have V1's values, keys and all, but for the first payday, and {sum(map(bool, more.values()))} have rows of V2's own after them", ", ".join(wrong[:5]))

        numbers = {t: [k for k, (_n, kind, _p) in enumerate(reversed(g.fields_of(t)), 1) if kind != "d" and not (kind[0] == "c" and kind[1:].isdigit())] for t in g.ADDED}      # a text may be empty, and a number may not
        empty = [t for t in g.ADDED if any(r[-k] == "" for r in rows(tmp / "v2" / f"CASCADE_{t}.csv") for k in numbers[t])]
        check(not empty, f"the numbers V2 adds to {len(g.ADDED)} of those tables have a value in every row", ", ".join(empty))

        said = run(engine, tmp / "gl.dts", at + ["DOTSCRIPT systems/cascade_erp/scripts/cascade_erp_gl.dts", "? GLOPEN()", "? GLCHECK()"])
        check("OK:" in said and "REFUSED" not in said, "the books are in the same tables, and the ledger's own check finds nothing wrong", said[-400:])

        lines = list(at)
        have = {t: len(g.ROWS.get(t, ())) for t in g.STUB}
        for t in g.STUB:
            lines += [f"USE CASCADE_{t}", f'? "HAS {t} " + STR(RECCOUNT())', "APPEND BLANK", f'? "NOW {t} " + STR(RECCOUNT()) + " " + STR({g.key_of(t)})', "CLOSE ALL"]
        said = [line.removeprefix(". ").split() for line in run(engine, tmp / "stubs.dts", lines).splitlines()]
        full = [t for t in g.STUB if ["HAS", t, str(have[t])] not in said]
        check(not full, f"{len(g.EMPTY)} tables start empty, and {len(g.ROWS)} with their sample rows", ", ".join(full[:5]))
        stuck = [t for t in g.STUB if ["NOW", t, str(have[t] + 1), str(have[t] + 1)] not in said]
        check(not stuck, "each takes a row, and gives it the next key", ", ".join(stuck[:5]))

print("FAILED" if failures else "ALL PASS")
sys.exit(1 if failures else 0)
