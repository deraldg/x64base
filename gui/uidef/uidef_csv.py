#!/usr/bin/env python3
"""Turn a UIDEF document into the rows of a house table. AIF-120, GUI app harness step 5.

An imported FoxPro form, or a screen an author_*.py wrote, is a FoxPro table
with its long text in an .fpt, which DotTalk++ reads and does not write. This
writes the same rows as a CSV, and DDL CREATE DBF X64 ... SEED CSV makes the
table a house app reads when it starts (dottalkpp/data/apps/README.md, "Designed
screens"). Do it once: from then on the table and its CSV are the screen.

    python uidef_csv.py STUDENTS_SCX.DBF STUDENTS_Form.csv
"""
import csv
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from _vfp import Dbf      # noqa: E402
import uidef              # noqa: E402


def write(document, out):
    names = [f[0] for f in uidef.FIELDS]
    rows = [r for r in Dbf(document).rows() if not r.get('_DELETED')]
    with open(out, 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f, lineterminator='\n')
        w.writerow(names)
        for r in rows:
            w.writerow([str(r[n] or '').replace('\r\n', '\n').strip() for n in names])
    return len(rows)


if __name__ == '__main__':
    print('%s -> %s   %d row(s)' % (sys.argv[1], sys.argv[2], write(sys.argv[1], sys.argv[2])))
