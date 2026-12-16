#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tools
# layer: bench
# owns: the bulk-write crossover sweep (where buffering stops paying)
# project: project.x64base.runtime
# lane: OI-088 bulk-write lane (crossover, 2026-12-15 PT)
# owner: member.derald
# status: experimental
"""Time every bulk-capable writer at several row counts, bulk on and off.

Owner question (member.derald, 2026-12-15 PT): "there must be a point where
using buffering is harder and slower than not using it when scope is small".
This measures that point instead of guessing it (gold rule: N comes from a
measurement).

How it works, so a student can follow it:
  * One engine process per (row count, mode). Mode "on" is the default build
    behaviour; mode "off" runs with DOTTALK_BULK=0 (the per-row path).
  * Inside the process, SET TIMER ON makes the engine print ELAPSED for every
    command line. Each timed command is preceded by `? "XOMARK <label>"`;
    the second ELAPSED after the mark is the timed command's own time
    (the first belongs to the `?`). Process start-up is never in a number.
  * Each writer runs --reps times, each into a fresh target table.
  * Output: one CSV row per (writer, rows, mode, rep) plus a markdown summary
    of medians and the on/off ratio per size.

Run from the data root's parent is not required: pass --exe and --data.
  python3 tools/bench/bulk_crossover.py --exe <dottalkpp> --data <scratch data root> --out <dir>
The data root must be a scratch copy: the sweep creates XO* tables in its dbf
folder and files in its tmp folder, and deletes the XO* tables it made.
"""
import argparse, csv, os, re, statistics, subprocess, sys
from pathlib import Path

WRITERS = ["APPEND", "IMPORT_CSV", "IMPORTSQL", "COPY_AS_X64", "SORT_TO",
           "SQLSEL_INSERT_KEY", "SQLSEL_INSERT_NOKEY", "EXPORT_CSV"]

def make_inputs(tmp: Path, n: int):
    rows = [(i, f"N{i:05d}") for i in range(n)]
    (tmp / f"xo_{n}.csv").write_text("A,B\n" + "".join(f"{a},{b}\n" for a, b in rows))
    (tmp / f"xo_{n}.psv").write_text("A|B\n" + "".join(f"{a}|{b}\n" for a, b in rows))
    return ", ".join(f"('{b}', {a})" for a, b in rows)   # (B, QTY)

def build_script(n: int, reps: int, values: str) -> str:
    L = ["SET TIMER ON",
         "CREATE X64 XOSRC (A N(8,0), B C(10))",
         f"IMPORTSQL FILE tmp/xo_{n}.psv TO XOSRC", "USE"]
    def timed(label, cmd, pre=(), post=("USE",), target=None):
        L.extend(pre)
        L.append(f'? "XOMARK {label}"')
        L.append(cmd)
        L.extend(post)
        if target:   # every timed write is checked: the target must hold n rows
            L.extend([f"USE {target}", f'? "XOCOUNT {label}"', "? RECCOUNT()", "USE"])
    for r in range(1, reps + 1):
        timed("APPEND", f"APPEND {n}",
              pre=(f"CREATE X64 XOA{r} (A N(8,0), B C(10))", f"USE XOA{r}"), target=f"XOA{r}")
        timed("IMPORT_CSV", f"IMPORT tmp/xo_{n}.csv",
              pre=(f"CREATE X64 XOI{r} (A N(8,0), B C(10))", f"USE XOI{r}"), target=f"XOI{r}")
        timed("IMPORTSQL", f"IMPORTSQL FILE tmp/xo_{n}.psv TO XOQ{r}",
              pre=(f"CREATE X64 XOQ{r} (A N(8,0), B C(10))",), target=f"XOQ{r}")
        timed("COPY_AS_X64", f"COPY TO XOC{r} AS X64", pre=("USE XOSRC",), target=f"XOC{r}")
        timed("SORT_TO", f"SORT TO XOS{r} ON B DESC", pre=("USE XOSRC",), target=f"XOS{r}")
        timed("SQLSEL_INSERT_KEY", f"SQLSEL INSERT INTO XOK{r} (B, QTY) VALUES {values}",
              pre=(f"CREATE X64 XOK{r} (SID N(8,0), B C(10), QTY N(8,0))",), post=(), target=f"XOK{r}")
        timed("SQLSEL_INSERT_NOKEY", f"SQLSEL INSERT INTO XON{r} (B, QTY) VALUES {values}",
              pre=(f"CREATE X64 XON{r} (B C(10), QTY N(8,0))",), post=(), target=f"XON{r}")
        timed("EXPORT_CSV", f"EXPORT TO tmp/xo_out_{r}.csv CSV", pre=("USE XOSRC",))
    L.append("USE")
    return "\n".join(L) + "\n"

ELAPSED = re.compile(r"^ELAPSED\s*:\s*([0-9.eE+-]+)\s*s")
MARK = re.compile(r"XOMARK (\S+)")

COUNT = re.compile(r"XOCOUNT (\S+)")

def counts_ok(out: str, n: int):
    """Every XOCOUNT line must be followed by the row count n."""
    bad, want = [], None
    for line in out.splitlines():
        line = line.strip()
        m = COUNT.search(line)
        if m and not line.startswith("?"):
            want = m.group(1); continue
        if want and re.fullmatch(r"\d+", line):
            if int(line) != n: bad.append((want, int(line)))
            want = None
    return bad

def parse(out: str):
    res, label, seen = [], None, 0
    for line in out.splitlines():
        m = MARK.search(line)
        if m and not line.lstrip().startswith("?"):
            label, seen = m.group(1), 0
            continue
        e = ELAPSED.match(line.strip())
        if e and label:
            seen += 1
            if seen == 2:
                res.append((label, float(e.group(1))))
                label = None
    return res

def clean(dbf: Path):
    for p in dbf.glob("XO*"):
        try: p.unlink()
        except IsADirectoryError: pass
    for p in dbf.glob("xo*"):
        try: p.unlink()
        except IsADirectoryError: pass

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", required=True)
    ap.add_argument("--data", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--sizes", default="1,10,100,1000,10000")
    ap.add_argument("--reps", type=int, default=7)
    ap.add_argument("--warmup", type=int, default=1,
                    help="reps dropped from the medians (first use of each code path)")
    a = ap.parse_args()
    data, out = Path(a.data).resolve(), Path(a.out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    tmp, dbf = data / "tmp", data / "dbf"
    tmp.mkdir(exist_ok=True)
    rows_out = []
    for n in [int(s) for s in a.sizes.split(",")]:
        values = make_inputs(tmp, n)
        script = out / f"xo_{n}.dts"
        script.write_text(build_script(n, a.reps, values))
        # Alternate which mode runs first, so a warm file cache does not
        # always favour the same side.
        order = ("on", "off") if n % 2 == 0 else ("off", "on")
        for mode in order:
            clean(dbf)
            env = dict(os.environ)
            env.pop("DOTTALK_BULK", None)
            if mode == "off":
                env["DOTTALK_BULK"] = "0"
            p = subprocess.run([a.exe, "--script", str(script)], cwd=str(data), env=env,
                               capture_output=True, text=True, errors="replace")
            (out / f"xo_{n}_{mode}.out").write_text(p.stdout + p.stderr)
            got = parse(p.stdout)
            bad = counts_ok(p.stdout, n)
            nchecked = p.stdout.count("XOCOUNT ") - p.stdout.count('? "XOCOUNT ')
            if bad or nchecked != 7 * a.reps:
                print(f"ERROR n={n} mode={mode}: row-count check failed {bad[:5]} "
                      f"({nchecked} checks seen)", file=sys.stderr)
                sys.exit(2)
            counts = {w: 0 for w in WRITERS}
            for label, sec in got:
                counts[label] = counts.get(label, 0) + 1
                rows_out.append({"writer": label, "rows": n, "mode": mode,
                                 "rep": counts[label], "seconds": sec})
            missing = [w for w in WRITERS if counts.get(w, 0) != a.reps]
            if missing:
                print(f"WARNING n={n} mode={mode}: missing timings for {missing}", file=sys.stderr)
            print(f"n={n} mode={mode}: {len(got)} timings", flush=True)
        clean(dbf)
    with open(out / "bulk_crossover.csv", "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=["writer", "rows", "mode", "rep", "seconds"])
        w.writeheader(); w.writerows(rows_out)
    # Summary: median ms per cell and on/off ratio (below 1.0 = bulk faster).
    sizes = sorted({r["rows"] for r in rows_out})
    med = {}
    for r in rows_out:
        if r["rep"] <= a.warmup:
            continue
        med.setdefault((r["writer"], r["rows"], r["mode"]), []).append(r["seconds"])
    lines = ["| writer | " + " | ".join(f"{n} rows on / off ms (ratio)" for n in sizes) + " |",
             "|---|" + "---|" * len(sizes)]
    for wname in WRITERS:
        cells = []
        for n in sizes:
            on = med.get((wname, n, "on")); off = med.get((wname, n, "off"))
            if not on or not off:
                cells.append("-"); continue
            mon, moff = statistics.median(on) * 1000, statistics.median(off) * 1000
            cells.append(f"{mon:.3f} / {moff:.3f} ({mon / moff if moff else 0:.2f})")
        lines.append(f"| {wname} | " + " | ".join(cells) + " |")
    (out / "bulk_crossover.md").write_text("\n".join(lines) + "\n")
    print("\n".join(lines))

if __name__ == "__main__":
    main()
