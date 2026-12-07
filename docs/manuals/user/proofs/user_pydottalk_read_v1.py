# User manual proof: reading a table from Python with pydottalk.
# Page: docs/manuals/user/pydottalk.md
# Run with the runner beside it (user_pydottalk_read_v1.ps1), which starts
# Python with -I so that PYTHONPATH, the user site and this folder are NOT on
# sys.path. The only extra path is the module folder given with --module-dir.
#
#   python -I user_pydottalk_read_v1.py --module-dir <build-pydottalk\python> <table.dbf>
#
# Read only: it opens one table, reads it and closes it. Nothing is written.
import argparse
import os
import sys

ap = argparse.ArgumentParser()
ap.add_argument("--module-dir", required=True)
ap.add_argument("table")
args = ap.parse_args()

# Point Python at the folder that holds pydottalk.cp312-win_amd64.pyd.
sys.path.insert(0, os.path.abspath(args.module_dir))

print("START user_pydottalk_read_v1")
print("python:", sys.version.split()[0])

# --- page section "First session" begins here ---
import pydottalk

print("module :", os.path.basename(pydottalk.__file__))
print("version:", pydottalk.version())

t = pydottalk.Dbf()
t.open(args.table)
print("open   :", t.is_open(), t.logical_name())

print("fields :", t.field_count())
for f in t.fields():
    print("  %-10s %s %3d %d" % (f["name"], f["type"], f["length"], f["decimals"]))

print("records:", t.rec_count())

t.top()
for _ in range(3):
    print("  rec %d: %s %s %s %s %s" % (
        t.recno(),
        t.get_field("SID"),
        t.get_field("LNAME"),
        t.get_field("FNAME"),
        t.get_field("MAJOR"),
        t.get_field("GPA"),
    ))
    t.skip(1)

# --- page section "Reading every record" ---
count = 0
deleted = 0
more = t.top()
while more:
    count += 1
    if t.is_deleted():
        deleted += 1
    more = t.skip(1)
print("loop   :", count, "records,", deleted, "deleted")
print("after loop: recno", t.recno(), "eof()", t.eof())

# --- page section "Closing" ---
t.close()
print("closed :", not t.is_open())
# --- page sections end here ---

print("END user_pydottalk_read_v1")
