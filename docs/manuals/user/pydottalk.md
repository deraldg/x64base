---
page_id: USER-PY-01
title: Reading tables from Python (pydottalk)
audience: users who write Python scripts and want to read DotTalk++ tables
status: DEVELOPMENT-RUNTIME-VERIFIED
maturity: M4
last_verified: 2026-12-06
runtime_scope: "Windows x64, Python 3.12.9, development tree; module pydottalk 0.4.0 built at 15e414af1, proof run at 992adadb5"
anchor: ANCHOR-PYTHON-BINDINGS
proofs:
  - proofs/user_pydottalk_read_v1.py
  - proofs/user_pydottalk_read_v1.ps1
  - proofs/user_pydottalk_read_v1.console.txt
  - proofs/user_pydottalk_import_RED.console.txt
---

# Reading tables from Python (pydottalk)

**pydottalk** is a Python module that opens DotTalk++ tables directly. It uses
the engine's own table code, so Python reads a `.dbf` exactly the way the
`dottalkpp` shell does. You get the fields, the record count and the field
values of each record as strings.

This page teaches the **read path only**: open a table, look at its fields,
read records, close it. The module can also write, but writing is not taught
here yet (see Caveats).

pydottalk is not a way to run DotTalk++ commands. There is no `SEEK`, no
`SET ORDER` and no command line in it. You move through a table by record
number.

## 1. Prerequisites

- **Windows x64** and a development tree (a clone of this repository).
- **Python 3.12, x64.** The module is built for one Python version, and its
  file name says which: `pydottalk.cp312-win_amd64.pyd` loads only in
  Python 3.12. In this tree use the repo venv:
  `.venv312\Scripts\python.exe`.
- **vcpkg with pybind11**, for the build: `vcpkg list pybind11` should show
  `pybind11:x64-windows`. Run vcpkg from a folder **other than** the clone
  root; the root has a `vcpkg.json`, so vcpkg refuses a plain install there.
- **MSVC 2022 and CMake 3.21 or later**, the same as for the engine.

The module is **not in the release zip**. The release package carries the
`dottalkpp` program and its data; pydottalk is built from source in a
development tree.

## 2. Build the module

```powershell
cd D:\code\ccode
.\build_pydottalk.ps1
```

This builds the module and nothing else (no `dottalkpp.exe`). It writes:

```text
build-pydottalk\python\pydottalk.cp312-win_amd64.pyd
```

`build-pydottalk\` is gitignored. Rebuild after you pull engine changes.

**Proof:** the developer chapter's build capture,
`docs/manuals/developer/evidence/dev-41/build_pydottalk.console.txt`
(exit 0, `Built OK`).

## 3. First session

**Purpose:** import the module, open a table, see its fields and record
count, and read the first three records.

Python has to find the `.pyd`. Put its folder on `sys.path` first:

```python
import sys
sys.path.insert(0, r"D:\code\ccode\build-pydottalk\python")
```

Then:

```python
import os
import pydottalk

print("module :", os.path.basename(pydottalk.__file__))
print("version:", pydottalk.version())

t = pydottalk.Dbf()
t.open(r"<folder>\STUDENTS.dbf")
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
```

- `pydottalk.Dbf()` makes a table handle. `open(path)` opens a `.dbf` by
  path. A relative path is taken from Python's current folder; there is no
  data root and no `SET PATH`.
- `fields()` returns one dictionary per field, with `name`, `type`,
  `length` and `decimals`.
- `top()` goes to record 1. `skip(1)` moves forward one record. `recno()`
  is the current record number.
- `get_field(name)` returns the value of one field of the current record, as
  a string. `read_record()` returns the whole record as a dictionary.

**Readback** (the sample table `dbf/x32/STUDENTS.dbf`, read from a scratch
copy):

```text
module : pydottalk.cp312-win_amd64.pyd
version: pydottalk 0.4.0
open   : True STUDENTS
fields : 9
  SID        N   8 0
  LNAME      C  20 0
  FNAME      C  15 0
  DOB        D   8 0
  GENDER     C   1 0
  MAJOR      C   4 0
  ENROLL_D   D   8 0
  GPA        N   4 2
  EMAIL      C  40 0
records: 200
  rec 1: 50000000 Taylor Quinn CSCI 2.97
  rec 2: 50000001 Martin Mason CSCI 3.59
  rec 3: 50000002 Ramirez Skyler HIST 2.58
```

Values come back as text: `GPA` is the string `"2.97"`, not a number.
Convert with `float()` or `int()` where you need to.

## 4. Reading every record

**Purpose:** visit each record once, for example to count or total.

```python
count = 0
deleted = 0
more = t.top()
while more:
    count += 1
    if t.is_deleted():
        deleted += 1
    more = t.skip(1)
print("loop   :", count, "records,", deleted, "deleted")
```

```text
loop   : 200 records, 0 deleted
```

Drive the loop with the return values: `top()` returns `False` on an empty
table, and `skip(1)` returns `False` when there is no next record.

> **Trap: do not loop on `eof()`.** `skip(1)` on the last record returns
> `False` and **stays on the last record**; it does not move past the end.
> So `eof()` stays `False` and `while not t.eof(): ... t.skip(1)` never ends.
> Measured: after the loop above, `recno()` is 200 and `eof()` is `False`.
> Open as OI-066.

Deleted records are visited too. `is_deleted()` tells you which they are;
skip them yourself if you need to. (`scan_records()` returns every record as
a list of dictionaries and leaves out deleted ones by default; it is in the
module but not proven on this page.)

## 5. Closing

```python
t.close()
print("closed :", not t.is_open())
```

```text
closed : True
```

Close every table you open. After `close()`, `is_open()` is `False`.

**Proof (sections 3 to 5):** `proofs/user_pydottalk_read_v1.py`, run by
`proofs/user_pydottalk_read_v1.ps1`, capture
`proofs/user_pydottalk_read_v1.console.txt`. The runner starts Python with
`-I`, puts only `build-pydottalk\python` on `sys.path`, and reads a scratch
copy of the committed `dottalkpp/data/dbf/x32/STUDENTS.dbf`
(`git show HEAD:<path>`). The capture shows the scratch file byte-identical
before and after the run.

```powershell
cd D:\code\ccode
pwsh -NoProfile -File docs\manuals\user\proofs\user_pydottalk_read_v1.ps1
```

## 6. Caveats

- **Read path only.** The module has `set_field`, `append_blank`,
  `write_current` and `delete_current`, but no user workflow for them is
  proven yet. Do not write to a table you care about through pydottalk.
- **Anyone who can import it can change any table the process can reach.**
  pydottalk is trusted by declaration (the Python binding trust contract);
  it has no login and no permission check.
- **Opening an x64 table can write a file (OI-062).** If an x64 table's
  `.dtx` memo sidecar is missing, `open()` creates one (4,096 bytes). With the
  sidecar present, the open writes nothing. When you copy an x64 table, copy
  `STUDENTS.*`, not just `STUDENTS.dbf`. The x32 table on this page has no
  sidecar and is not affected.
- **Do not put the `bindings\` folder on `sys.path`.** `bindings\pydottalk\`
  is a source folder with no `__init__.py`. With `bindings\` on the path and
  no built module, `import pydottalk` "succeeds" and returns an empty
  namespace package; the first call then fails with an `AttributeError` that
  looks like a missing function. Point `sys.path` at
  `build-pydottalk\python` only.
- **`eof()` does not turn true at the end of a table (OI-066).** Loop on the
  return values of `top()` and `skip(1)`, as in section 4.
- **No indexes or orders.** Records come in physical order. There is no
  `SEEK`; to find a record, loop and compare.
- **Use a scratch copy of shared sample data** when you experiment, as the
  proof does.

## 7. Troubleshooting

**`ModuleNotFoundError: No module named 'pydottalk'`.** Two causes give
exactly this message (both measured in
`proofs/user_pydottalk_import_RED.console.txt`):

1. The module folder is not on `sys.path`, or the module was never built.
   Check that `build-pydottalk\python\pydottalk.cp312-win_amd64.pyd` exists;
   if not, run `.\build_pydottalk.ps1`.
2. **The wrong Python.** A `cp312` module is invisible to Python 3.11, 3.13
   or any other version, so the message is the same. Check with
   `python -c "import sys; print(sys.version)"` and use
   `.venv312\Scripts\python.exe`.

**`AttributeError: module 'pydottalk' has no attribute 'version'`.** You
imported the empty namespace package from `bindings\` (see Caveats;
measured in `docs/manuals/developer/evidence/dev-41/package_tests.console.txt`).
Print `pydottalk.__file__`: it should end in `.pyd`.

## For developers

How the module is built, its full API, the build presets and index modes, and
the open gaps (two `Table` helper classes, smokes that point at an old build
folder, untracked runners) are in the developer chapter
`docs/manuals/developer/dev/dev-41-pydottalk.md`, with its evidence in
`docs/manuals/developer/evidence/dev-41/`.
