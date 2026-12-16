# @dottalk.file v1
# subsystem: bindings
# layer: test
# owns: Linux ODBC client checks (pyodbc, isql, iusql) against the Cascade ERP oracle
# project: project.x64base.odbc
# lane: AIF-203
# owner: member.derald
# status: experimental
# entry: python3 tools/odbc_inspect/clients/linux_clients_check.py <driver .so> [<cascade bundle dir>]
# invoked_by: manual; docs/maintenance/X64BASE_ODBC_LINUX_PDLC_V1.md (L4)
"""Linux client checks for the x64base ODBC driver (AIF-203 L4).

usage: linux_clients_check.py <driver .so> [<cascade bundle dir>]

Two clients that only exist off Windows talk to the driver through unixODBC:
pyodbc (Python DB-API) and unixODBC's own isql / iusql (ANSI and Unicode
command-line clients). Each one reads a COPY of the Cascade ERP tables, and
every answer is graded against the bundle's SQLite carrier, the same oracle the
probe matrix uses (cascade_oracle.py): row count of every table, and the GL
journal debit and credit totals.

The driver is registered in a temporary ODBCSYSINI directory (odbcinst.ini and
odbc.ini of its own) that is removed at the end, so nothing in /etc or the
user's home is read or changed. Needs: pip install pyodbc; apt install
unixodbc (isql/iusql). A missing client prints SKIP, never PASS.
Exit 0 when every check that ran passed, 1 on a failure, 2 on bad input.
"""
import os
import pathlib
import shutil
import sqlite3
import subprocess
import sys
import tempfile

DRIVER_NAME = 'x64base-linux-clients-check'
DSN = 'x64base_cascade_check'


def oracle(bundle):
    db = bundle / 'sqlite' / 'cascade_precision_mfg_erp.sqlite'
    con = sqlite3.connect(f'file:{db}?mode=ro', uri=True)
    counts = {}
    for f in sorted((bundle / 'dbf').glob('CASCADE_*.dbf')):
        name = f.stem[len('CASCADE_'):]
        counts[f.stem] = con.execute(f'SELECT COUNT(*) FROM "{name}"').fetchone()[0]
    debit, credit = con.execute('SELECT SUM(Debit), SUM(Credit) FROM GL_Journal').fetchone()
    con.close()
    return counts, round(debit, 2), round(credit, 2)


def main(argv):
    if len(argv) not in (2, 3):
        print(__doc__)
        return 2
    so = pathlib.Path(argv[1]).resolve()
    root = pathlib.Path(__file__).resolve().parents[3]
    bundle = pathlib.Path(argv[2]).resolve() if len(argv) == 3 else root / 'dottalkpp' / 'data' / 'systems' / 'cascade_erp'
    if not so.is_file() or not (bundle / 'dbf').is_dir():
        print(f'missing driver {so} or bundle {bundle}/dbf')
        return 2
    counts, debit, credit = oracle(bundle)
    work = pathlib.Path(tempfile.mkdtemp(prefix='x64base-linux-clients-'))
    results = []

    def check(client, what, ok, detail=''):
        results.append(ok)
        print(f"  {'PASS' if ok else 'FAIL'}  {client:7} {what}" + (f'  ({detail})' if detail else ''))

    try:
        data = work / 'cascade'
        data.mkdir()
        for f in (bundle / 'dbf').glob('CASCADE_*.dbf'):
            shutil.copy2(f, data / f.name)
        ini = work / 'odbcini'
        ini.mkdir()
        (ini / 'odbcinst.ini').write_text(f'[{DRIVER_NAME}]\nDriver={so}\n')
        (ini / 'odbc.ini').write_text(f'[{DSN}]\nDriver={DRIVER_NAME}\nDATABASE={data}\n')
        os.environ.update(ODBCSYSINI=str(ini), ODBCINSTINI='odbcinst.ini', ODBCINI=str(ini / 'odbc.ini'))
        print(f'x64base ODBC Linux client checks: driver {so.name}, {len(counts)} Cascade tables, oracle {bundle.name}/sqlite')

        # ---- pyodbc ----------------------------------------------------------
        try:
            import pyodbc
        except ImportError:
            pyodbc = None
            print('  SKIP  pyodbc  not installed (pip install pyodbc)')
        if pyodbc:
            for how, cs in (('DRIVER=', f'DRIVER={{{DRIVER_NAME}}};DATABASE={{{data}}};'), ('DSN=', f'DSN={DSN};')):
                con = pyodbc.connect(cs, autocommit=True)
                cur = con.cursor()
                tables = sorted(r.table_name for r in cur.tables(tableType='TABLE'))
                want = sorted(counts)
                check('pyodbc', f'{how} SQLTables lists the {len(want)} tables',
                      [t.upper() for t in tables] == [t.upper() for t in want], f'{len(tables)} listed')
                bad = []
                for t, n in counts.items():
                    got = cur.execute(f'SELECT COUNT(*) FROM {t}').fetchone()[0]
                    if int(got) != n:
                        bad.append(f'{t} {got}!={n}')
                check('pyodbc', f'{how} row counts match the oracle ({len(counts)} tables)', not bad, ', '.join(bad[:5]))
                d, c = cur.execute('SELECT SUM(Debit), SUM(Credit) FROM CASCADE_GL_Journal').fetchone()
                check('pyodbc', f'{how} GL journal totals', (round(float(d), 2), round(float(c), 2)) == (debit, credit),
                      f'{float(d):.2f}/{float(c):.2f} vs {debit:.2f}/{credit:.2f}')
                con.close()

        # ---- isql / iusql ----------------------------------------------------
        sql = 'SELECT COUNT(*) FROM CASCADE_Customers\n'
        for tool in ('isql', 'iusql'):
            exe = shutil.which(tool)
            if not exe:
                print(f'  SKIP  {tool:7} not installed (apt install unixodbc)')
                continue
            p = subprocess.run([exe, '-b', '-d,', DSN], input=sql, capture_output=True, text=True, timeout=60)
            lines = [x.strip() for x in p.stdout.splitlines() if x.strip()]
            want = str(counts['CASCADE_Customers'])
            check(tool, 'connects by DSN and counts CASCADE_Customers', p.returncode == 0 and want in lines,
                  f'exit {p.returncode}, out {lines[:3]}, err {p.stderr.strip()[:120]}')
    finally:
        for k in ('ODBCSYSINI', 'ODBCINSTINI', 'ODBCINI'):
            os.environ.pop(k, None)
        shutil.rmtree(work, ignore_errors=True)
    verdict = 'PASS' if results and all(results) else 'FAIL'
    print(f'LINUX_CLIENTS_VERDICT: {verdict} ({sum(results)}/{len(results)})')
    return 0 if verdict == 'PASS' else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv))
