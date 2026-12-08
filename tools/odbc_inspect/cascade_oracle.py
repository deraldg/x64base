# @dottalk.file v1
# subsystem: bindings
# layer: test
# owns: Cascade ERP row-count oracle for the ODBC inspection harness
# project: project.x64base.odbc
# lane: AIF-177
# owner: member.derald
# status: experimental
# invoked_by: tools/odbc_inspect/Invoke-OdbcInspection.ps1
"""Row counts for the Cascade ERP probes, read from the bundle's SQLite carrier.

usage: cascade_oracle.py <sqlite file> <dbf folder> <out.json>

For every CASCADE_<name>.dbf in the folder, counts the rows of <name> (table or
view) in the SQLite carrier, the V1 data authority for the bundle and the same
oracle SQLSEL_CASCADE grades against. The driver cannot have moved these
numbers, so a count the driver reports differently is the driver's finding.
Also writes the GL_Journal debit and credit totals. Opens SQLite read-only.
Exit 0 on success, 2 on a missing input or a table with no SQLite twin.
"""
import json
import pathlib
import sqlite3
import sys


def main(argv):
    if len(argv) != 4:
        print(__doc__)
        return 2
    carrier, dbf_dir, out = pathlib.Path(argv[1]), pathlib.Path(argv[2]), pathlib.Path(argv[3])
    if not carrier.is_file() or not dbf_dir.is_dir():
        print(f"cascade_oracle: missing input ({carrier} / {dbf_dir})")
        return 2
    con = sqlite3.connect(f"file:{carrier.as_posix()}?mode=ro", uri=True)
    names = {n.lower(): n for (n,) in con.execute(
        "SELECT name FROM sqlite_master WHERE type IN ('table','view')")}
    counts, missing = {}, []
    for f in sorted(dbf_dir.glob("CASCADE_*.dbf")):
        stem = f.stem
        twin = names.get(stem[len("CASCADE_"):].lower())
        if twin is None:
            missing.append(stem)
            continue
        counts[stem] = con.execute(f'SELECT COUNT(*) FROM "{twin}"').fetchone()[0]
    debit, credit = con.execute(
        "SELECT printf('%.2f', SUM(Debit)), printf('%.2f', SUM(Credit)) FROM GL_Journal").fetchone()
    con.close()
    if missing:
        print("cascade_oracle: no SQLite twin for " + ", ".join(missing))
        return 2
    out.write_text(json.dumps({"Carrier": str(carrier), "Counts": counts,
                               "GlDebit": debit, "GlCredit": credit}, indent=1), encoding="utf-8")
    print(f"cascade_oracle: {len(counts)} tables, GL debit {debit} credit {credit}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
