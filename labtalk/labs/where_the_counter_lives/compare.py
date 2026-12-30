"""Compare two homes for an AUTOINC counter of a dBASE or FoxPro 2.6 table.

    python compare.py <program A> <program B> <plain old program> <folder for the records>

A keeps the counter in a table beside the data (SYSKEYSEQ), B in spare bytes of the table's own header. Every answer
is what the programs did; nothing is graded here. Tables are made in temporary folders. Writes speed.csv, safety.csv
and transcript.txt.
"""
import csv, os, platform, shutil, statistics, struct, subprocess, sys, tempfile, threading, time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "src/tests"))
from test_two_program_writes_cli import Program  # noqa: E402

A, B, OLD = (str(Path(p).resolve()) for p in sys.argv[1:4])
OUT = Path(sys.argv[4]); OUT.mkdir(parents=True, exist_ok=True)
WAYS = [("table", A), ("header", B)]
log = open(OUT / "transcript.txt", "w", encoding="utf-8")


def folder():
    f = Path(tempfile.mkdtemp(prefix="counter_"))
    for s in ("dbf", "indexes", "lmdb", "schemas"):
        (f / s).mkdir()
    return f


def run(exe, f, *lines):
    p = Program(exe, f, table=None)
    try:
        said = p.say(*lines)
    finally:
        p.quit()
    log.write(f"--- {Path(exe).parent.name}: {' | '.join(lines)}\n{said}\n")
    return said


def rows(f, name="T", at=None):
    """The ID column, blank as '-', read from the file itself; deleted rows get a star."""
    d = (at or next(q for q in (f / "dbf").iterdir() if q.name.upper() == name + ".DBF")).read_bytes()
    n, head, size = struct.unpack("<IHH", d[4:12])
    w = d[32 + 16]
    return [("*" if d[head + i * size] == 0x2A else "") + (d[head + i * size + 1: head + i * size + 1 + w].decode("latin1").strip() or "-")
            for i in range(n)]


def show(r):
    return " ".join(r) if len(r) <= 14 else f"{len(r)} rows"


MAKE = ["CREATE FOX26 T (ID AUTOINC, NAME C(10))"]


# ---- speed ------------------------------------------------------------------
def speed(rounds):
    out = []
    jobs = {"100 rows, one APPEND each": ["APPEND"] * 100, "2000 rows, one APPEND 2000": ["APPEND 2000"],
            "500 rows, one COMMIT": ["TABLE ON", "APPEND 500", "COMMIT", "TABLE OFF"],
            "100 rows, one SQL INSERT each": ["SQLSEL INSERT INTO T (NAME) VALUES ('x')"] * 100}
    plain = ["CREATE FOX26 T (ID N(10,0), NAME C(10))"]
    for n in range(rounds):
        for way, exe, make in [("none, program A", A, plain), ("table", A, MAKE), ("none, program B", B, plain), ("header", B, MAKE)]:
            for job, lines in jobs.items():
                f = folder()
                p = Program(exe, f, table=None)
                p.say(*make)
                t = time.perf_counter(); p.say(*lines); t = time.perf_counter() - t
                p.quit(); shutil.rmtree(f, ignore_errors=True)
                out.append((n + 1, job, way, round(t, 4)))
    with open(OUT / "speed.csv", "w", newline="", encoding="utf-8") as h:
        w = csv.writer(h); w.writerow(["round", "job", "counter", "seconds"]); w.writerows(out)
    for job in jobs:
        print(job)
        for way in ("none, program A", "table", "none, program B", "header"):
            v = [r[3] for r in out if r[1] == job and r[2] == way]
            print(f"   {way:16} median {statistics.median(v):6.2f}  from {min(v):.2f} to {max(v):.2f}")


# ---- safety -----------------------------------------------------------------
results = []


def note(test, way, did):
    results.append((test, way, did)); print(f"{test} | {way} | {did}")


def fox(f, *sql):
    """SQL through Microsoft's Visual FoxPro OLE DB driver (32-bit)."""
    s = f / "fox.ps1"
    s.write_text('param($d)\n$c=New-Object System.Data.OleDb.OleDbConnection("Provider=VFPOLEDB.1;Data Source=$d;Collating Sequence=machine;");$c.Open()\n'
                 + "".join(f"try{{$k=$c.CreateCommand();$k.CommandText=\"{q}\";[void]$k.ExecuteNonQuery();'ok'}}catch{{'ERR '+$_.Exception.InnerException.Message+$_.Exception.Message}}\n" for q in sql)
                 + "$c.Close()\n", encoding="ascii")
    ps = os.path.expandvars(r"%SystemRoot%\SysWOW64\WindowsPowerShell\v1.0\powershell.exe")
    r = subprocess.run([ps, "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(s), str(f / "dbf")], capture_output=True, text=True, timeout=120)
    log.write(f"--- FoxPro driver: {sql}\n{r.stdout}{r.stderr}\n")
    return r.stdout.split("\n")


def tfile(f, name="T"):
    return next(q for q in (f / "dbf").iterdir() if q.name.upper() == name + ".DBF")


def catalog(f):
    return next(q for q in (f / "schemas").iterdir() if q.name.upper() == "SYSKEYSEQ.DBF")


def safety():
    for way, exe in WAYS:
        f = folder()
        run(exe, f, *MAKE, "APPEND 4", "GO 4", "DELETE", "PACK", "USE T", "APPEND", "CLOSE")
        note("PACK removes row 4, then a new row", way, show(rows(f)))
        run(exe, f, "USE T", "ZAP CONFIRM", "USE T", "APPEND", "CLOSE")
        note("then ZAP and a new row", way, show(rows(f)))

        f = folder()
        run(exe, f, *MAKE, "APPEND 3", "GO 3", "DELETE", "PACK", "USE T", "FIELDMGR APPEND EXTRA C(4)", "CLOSE", "USE T", "APPEND", "CLOSE")
        note("a field is added with FIELDMGR, then a new row (3 was used and packed)", way, show(rows(f)))

        f = folder(); g = Path(tempfile.mkdtemp(prefix="counter_alone_")); (g / "dbf").mkdir()
        run(exe, f, *MAKE, "APPEND 3", "CLOSE")
        shutil.copy(tfile(f), g / "dbf" / "T.dbf")
        said = run(exe, f, f"USE {(g / 'dbf' / 'T.dbf').as_posix()}", "SET AUTOINC", "APPEND", "CLOSE")
        note("only the .dbf is copied to another folder, then a new row", way, show(rows(g)))

        f = folder()
        run(exe, f, *MAKE, "APPEND 3", "CLOSE"); tfile(f).rename(f / "dbf" / "R.dbf")
        run(exe, f, "USE R", "APPEND", "CLOSE")
        note("the file is renamed outside DotTalk++, then a new row", way, show(rows(f, "R")))

        f = folder()
        run(exe, f, *MAKE, "APPEND 3", "CLOSE"); shutil.copy(tfile(f), f / "old.bak")
        run(exe, f, "USE T", "APPEND 3", "CLOSE"); shutil.copy(f / "old.bak", tfile(f))
        run(exe, f, "USE T", "APPEND", "CLOSE")
        note("the .dbf is restored from a backup with 3 rows after 6 were used", way, show(rows(f)))

        f = folder(); run(exe, f, *MAKE, "CLOSE")
        ps = [Program(exe, f, table=None) for _ in range(2)]
        for p in ps: p.say("USE T")
        said = [[], []]

        def work(i):
            for k in range(50):
                said[i].append(ps[i].say("APPEND", "APPEND 3", "TABLE ON", "APPEND 2", "COMMIT", "TABLE OFF"))
        th = [threading.Thread(target=work, args=(i,)) for i in range(2)]
        t = time.perf_counter(); [x.start() for x in th]; [x.join() for x in th]; t = time.perf_counter() - t
        for p in ps: p.quit()
        for s in said: log.write("--- writer\n" + "".join(s))
        r = rows(f); used = [x for x in r if x != "-"]
        note("two programs add 300 rows each at the same time", way,
             f"{len(r)} of 600 rows got in (the rest were refused: table locked), {len(used) - len(set(used))} repeated numbers, {r.count('-')} without a number, highest {max(map(int, used))}, {t:.1f} s")

        f = folder(); run(exe, f, *MAKE, "APPEND 3", "CLOSE")
        r = fox(f, "INSERT INTO T (ID,NAME) VALUES (9,'fox')", "UPDATE T SET NAME='upd' WHERE ID=2")
        run(exe, f, "USE T", "APPEND", "CLOSE")
        note("FoxPro's driver adds row 9 and changes row 2, then a new row", way, show(rows(f)) + ("" if r[0].startswith("ok") else "  " + r[0]))
        r = fox(f, "ALTER TABLE T ADD COLUMN MORE C(3)")
        run(exe, f, "USE T", "SET AUTOINC", "APPEND", "CLOSE")
        note("FoxPro's driver then adds a field, then a new row", way, show(rows(f)) + f"  (file type 0x{tfile(f).read_bytes()[0]:02x}; {r[0].strip()[:90]})")

        f = folder(); run(exe, f, *MAKE, "APPEND 3", "CLOSE")
        fox(f, "INSERT INTO T (ID,NAME) VALUES (5,'fox')", "INSERT INTO T (ID,NAME) VALUES (2,'fox')")
        run(exe, f, "USE T", "APPEND 3", "CLOSE")
        note("FoxPro's driver adds rows 5 and 2 (out of order), then 3 new rows", way, show(rows(f)))

        f = folder(); run(exe, f, *MAKE, "APPEND 3", "CLOSE")
        run(OLD, f, "USE T", "APPEND", "GO 1", "DELETE", "PACK", "CLOSE"); run(exe, f, "USE T", "APPEND", "CLOSE")
        note("an older DotTalk++ adds a row and packs row 1 away, then a new row", way, show(rows(f)))

        def lose(f):
            if way == "table": catalog(f).unlink()
            else:
                d = bytearray(tfile(f).read_bytes()); d[56:63] = bytes(7); tfile(f).write_bytes(d)

        f = folder(); run(exe, f, *MAKE, "APPEND 3", "CLOSE"); lose(f)
        said = run(exe, f, "USE T", "APPEND", "CLOSE")
        note("the counter is lost, then a new row", way, show(rows(f)))
        said = run(exe, f, "USE T", "SET AUTOINC FIELD ID", "APPEND", "CLOSE")
        note("the field is declared again, then a new row", way, show(rows(f)))

        f = folder(); run(exe, f, *MAKE, "APPEND 9", "GO 9", "DELETE", "GO 8", "DELETE", "PACK", "CLOSE")
        if way == "table":   # the 10 in NEXT_NO becomes 00
            q = catalog(f); d = bytearray(q.read_bytes()); i = d.rindex(b"10"); d[i:i + 2] = b" 8"; q.write_bytes(d)
        else:
            d = bytearray(tfile(f).read_bytes()); assert d[58] == 10; d[58] = 8; tfile(f).write_bytes(d)
        run(exe, f, "USE T", "APPEND", "CLOSE")
        note("8 and 9 were used and packed; one byte of the counter (10) is damaged to 8; a new row", way, show(rows(f)))

        rep = blank = total = 0
        for k in range(12):
            f = folder(); run(exe, f, *MAKE, "CLOSE")
            p = Program(exe, f, table=None); p.say("USE T")
            p.process.stdin.write("APPEND\nAPPEND 5\n" * 200); p.process.stdin.flush()
            time.sleep(0.15 + 0.07 * k); p.process.kill(); p.process.wait(); p.process.stdout.close()
            before = len(rows(f)); run(exe, f, "USE T", "APPEND 2", "CLOSE")
            r = rows(f); used = [x for x in r if x != "-"]; rep += len(used) - len(set(used)); blank += r.count("-"); total += len(r)
        note("12 times: the program is killed while adding rows, then 2 new rows", way, f"{total} rows, {rep} repeated numbers, {blank} without a number")
    with open(OUT / "safety.csv", "w", newline="", encoding="utf-8") as h:
        w = csv.writer(h); w.writerow(["test", "counter", "result"]); w.writerows(sorted(results, key=lambda r: [x[0] for x in results].index(r[0])))


print(platform.platform(), time.strftime("%Y-%m-%d %H:%M"))
if "--safety" not in sys.argv: speed(5)
if "--speed" not in sys.argv: safety()
