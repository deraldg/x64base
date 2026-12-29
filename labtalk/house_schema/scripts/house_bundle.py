#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: labtalk
# layer: tool
# owns: makes the feed for, builds and checks the LabTalk house schema
# project: project.x64base.runtime
# lane: AIF-200
# owner: member.derald
# status: candidate
# entry: python labtalk/house_schema/scripts/house_bundle.py feed --verify
# invoked_by: manual
"""LabTalk house schema (AIF-200): a forked, DDL-first copy of My Community College (MCC).

Subcommands
  feed    Read the frozen original (dottalkpp/data/dbf/MyCommunityCollege.zip), apply the written
          repair rules (README, "Repair rules"), append the hand-written house additions
          (labtalk/house_schema/additions/<TABLE>.psv, rule 7), and write
          labtalk/house_schema/feed/<TABLE>.psv. The feed is committed: the house copy evolves
          from it, the zip stays the MCC fixture.
  build   Write build.dts / open.dts into the derived folder dottalkpp/data/systems/labtalk_house/
          and run the engine: DDL VALIDATE, DDL CREATE DBF X64, IMPORTSQL, CDX, BUILDLMDB.
  check   One engine run of SQLSEL load checks taken from the DDL files: row count per table,
          duplicate keys per declared primary key, orphan rows per declared relation. Every
          answer must be the expected number (rows) or 0 (keys, orphans).
  all     feed --verify, build, check.
  sysorg  (S3) Write, never run, two owner scripts into the derived scripts/ folder:
          sysorg_mirror_<inst>.dts adds the campus root org.labtalk, the instance
          org.labtalk.<inst>, one Department per DEPT row and one Class per CLASSES row (under its
          course's department) with USER ORG ADD ... TYPE ... PARENT; sysorg_retire_<inst>.dts
          retires the instance subtree (USER ORG RETIRE ... TREE). Rows only: no members, no role
          bindings, no permissions (ruling H-f). The owner runs them after USER LOGIN, in the
          REPL: DOTSCRIPT <file>. Re-running the mirror adds nothing ("already present").
  moodle  (S4) Write Moodle's standard upload CSVs for the instance into the derived folder
          moodle/<inst>/: categories.csv (campus > instance > department; idnumber = the S3
          SYSORG key), courses.csv (one course per class section, for tool_uploadcourse),
          users.csv (students + teachers with their enrolments, for tool_uploaduser; no
          password column) and expect.json. labtalk/lti/sandbox/moodle_sandbox.sh house-seed
          loads them. Never touches LTI101 (ruling H-g).
  accounts  (ruling H-n) Write, never run, two owner scripts into the derived scripts/ folder for
          the named house people in labtalk/house_schema/accounts/<inst>.psv:
          accounts_admit_<inst>.dts (USER ADD member.labtalk.<inst>.t<TID> / .s<SID> HUMAN <role>,
          then USER ORG BIND to the person's department org from the S3 mirror) and
          accounts_remove_<inst>.dts (USER DELETE each). No passwords, tokens, invites or e-mail.

Pure Python (stdlib only). The engine is the dottalkpp binary given by --engine, run with
--script from dottalkpp/data (default: dottalkpp/bin/dottalkpp[.exe]).
All people in this schema are fictional. The original dataset was invented by ChatGPT (OpenAI)
about July 2025.
"""
from __future__ import annotations

import argparse
import collections
import io
import json
import re
import struct
import subprocess
import sys
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
BUNDLE = HERE.parent
ROOT = BUNDLE.parents[1]
DATA = ROOT / "dottalkpp" / "data"
ZIP = DATA / "dbf" / "MyCommunityCollege.zip"
SCHEMAS = BUNDLE / "schemas"
FEED = BUNDLE / "feed"
ADDITIONS = BUNDLE / "additions"
ACCOUNTS = BUNDLE / "accounts"
OUT = DATA / "systems" / "labtalk_house"
VALIDATOR = ROOT / "src" / "cli" / "schema_json_v1.schema.json"

# Load order: parents before children.
TABLES = ["DEPT", "BUILDING", "ROOMS", "TERMS", "MAJORS", "TEACHERS", "STUDENTS", "COURSES",
          "CLASSES", "STUD_MAJ", "TASSIGN", "ENROLL"]
EMAIL_DOMAINS = {"student.mcc.edu": "student.mcc.example", "mcc.edu": "mcc.example"}
EMAIL_OK = re.compile(r"^[a-z0-9._-]+@([a-z0-9-]+\.)*example$")


def ddl(t: str) -> dict:
    return json.loads((SCHEMAS / f"{t}.schema.json").read_text(encoding="utf-8"))


# ---------------------------------------------------------------- the frozen original

def read_dbf3(raw: bytes):
    """dBase III reader: (fields, rows). Field = (name, type, length, decimals); rows are dicts of
    stripped text, deleted rows skipped."""
    n, hl, rl = struct.unpack("<IHH", raw[4:12])
    fields, o = [], 32
    while raw[o] != 0x0D:
        fields.append((raw[o:o + 11].split(b"\0")[0].decode("ascii"), chr(raw[o + 11]), raw[o + 16], raw[o + 17]))
        o += 32
    rows = []
    for i in range(n):
        r = raw[hl + i * rl: hl + (i + 1) * rl]
        if r[:1] == b"*":
            continue
        p, d = 1, {}
        for name, _t, ln, _dc in fields:
            d[name] = r[p:p + ln].decode("latin-1").strip()
            p += ln
        rows.append(d)
    return fields, rows


def read_original() -> dict:
    out = {}
    with zipfile.ZipFile(ZIP) as z:
        for t in TABLES:
            out[t] = read_dbf3(z.read(f"MyCommunityCollege/{t}.DBF"))[1]
    return out


# ---------------------------------------------------------------- repair rules (README)

def repair(src: dict) -> tuple[dict, dict]:
    """Apply the written repair rules. Returns (tables, report). Deterministic: same zip, same feed."""
    T = {t: [dict(r) for r in rows] for t, rows in src.items()}
    rep = {}

    # Rule 1: e-mail domains move to the reserved .example domain (mcc.edu is a real college).
    n = 0
    for t in ("STUDENTS", "TEACHERS"):
        for r in T[t]:
            local, _, dom = r["EMAIL"].partition("@")
            r["EMAIL"] = f"{local}@{EMAIL_DOMAINS[dom]}"
            n += 1
    rep["rule1_emails_rewritten"] = n

    # Rule 2: ROOMS.ROOM was cut to C(8) ("BLDG01-1"). Number rooms within each building in file
    # order from 101: BLDG01-101, BLDG01-102, ...
    seq = collections.Counter()
    for r in T["ROOMS"]:
        seq[r["BLDG"]] += 1
        r["ROOM"] = f"{r['BLDG']}-{100 + seq[r['BLDG']]}"
    rep["rule2_rooms_renumbered"] = len(T["ROOMS"])

    # Rule 4 (before 3, it renames sections): CLASSES.CLS_ID = TERM + CID + "-" + two-digit SEC.
    # A second row with the same TERM+CID+SEC takes the next free section number of that course
    # in that term.
    used = collections.defaultdict(set)
    for r in T["CLASSES"]:
        used[(r["TERM"], r["CID"])].add(int(r["SEC"]))
    seen, moved = set(), 0
    for r in T["CLASSES"]:
        k = (r["TERM"], r["CID"], int(r["SEC"]))
        r["_ORIG"] = r["CLS_ID"]
        if k in seen:
            s = max(used[(r["TERM"], r["CID"])]) + 1
            used[(r["TERM"], r["CID"])].add(s)
            r["SEC"] = str(s)
            moved += 1
        seen.add((r["TERM"], r["CID"], int(r["SEC"])))
        r["CLS_ID"] = f"{r['TERM']}{r['CID']}-{int(r['SEC']):02d}"
    rep["rule4_sections_renumbered"] = moved

    # Rule 3: CLASSES.ROOM only kept its building. Pick the smallest room in that building whose
    # CAP holds the class CAP (ties: lowest ROOM); if none holds it, the largest room.
    rooms = collections.defaultdict(list)
    for r in T["ROOMS"]:
        rooms[r["BLDG"]].append((int(r["CAP"]), r["ROOM"]))
    for r in T["CLASSES"]:
        bldg = r["ROOM"].split("-")[0]
        cand = sorted(rooms[bldg])
        fit = [x for x in cand if x[0] >= int(r["CAP"])]
        r["ROOM"] = (fit[0] if fit else max(cand))[1]
    rep["rule3_class_rooms_assigned"] = len(T["CLASSES"])

    # Rule 5: an ENROLL row whose old CLS_ID names several sections goes to the section with the
    # fewest enrolments so far (ENR_ID order; ties: lowest SEC).
    by_orig = collections.defaultdict(list)
    for r in T["CLASSES"]:
        by_orig[r["_ORIG"]].append(r)
    load = collections.Counter()
    amb = 0
    for e in sorted(T["ENROLL"], key=lambda e: int(e["ENR_ID"])):
        secs = by_orig[e["CLS_ID"]]
        if len(secs) > 1:
            amb += 1
        pick = min(secs, key=lambda c: (load[c["CLS_ID"]], int(c["SEC"])))
        load[pick["CLS_ID"]] += 1
        e["CLS_ID"] = pick["CLS_ID"]
    rep["rule5_enrolments_assigned_a_section"] = amb

    # Rule 6: TASSIGN has one row per section. Match by old CLS_ID + TID; when one teacher teaches
    # several sections of it, take them in SEC order.
    pool = collections.defaultdict(list)
    for c in sorted(T["CLASSES"], key=lambda c: int(c["SEC"])):
        pool[(c["_ORIG"], c["TID"])].append(c["CLS_ID"])
    for a in T["TASSIGN"]:
        a["CLS_ID"] = pool[(a["CLS_ID"], a["TID"])].pop(0)
    rep["rule6_assignments_matched"] = len(T["TASSIGN"])
    for c in T["CLASSES"]:
        del c["_ORIG"]
    return T, rep


# ---------------------------------------------------------------- feed

def cell(f: dict, v: str) -> str:
    if v == "":
        return ""
    if f["type"] == "D":
        return f"{v[0:4]}-{v[4:6]}-{v[6:8]}"
    if f["type"] == "N":
        d = f.get("decimals", 0)
        return f"{float(v):.{d}f}" if d else str(int(float(v)))
    if "|" in v or "\\" in v:
        raise SystemExit(f"{f['name']}: value holds a pipe or backslash: {v!r}")
    return v


def feed_text(t: str, rows: list) -> str:
    fields = ddl(t)["fields"]
    buf = io.StringIO()
    buf.write("|".join(f["name"] for f in fields) + "\n")
    for r in rows:
        buf.write("|".join(cell(f, r[f["name"]]) for f in fields) + "\n")
    return buf.getvalue()


# Rule 7: the house copy grows by hand-written additions, appended after the repaired rows. Each
# additions/<TABLE>.psv is already in feed form (same header as the feed); its rows are checked by
# the same tests as the rest (widths, keys, relations, .example e-mails).

def additions_rows(t: str) -> list:
    p = ADDITIONS / f"{t}.psv"
    if not p.exists():
        return []
    lines = p.read_text(encoding="utf-8").splitlines()
    head = [f["name"] for f in ddl(t)["fields"]]
    if lines[0].split("|") != head:
        raise SystemExit(f"additions/{t}.psv: header {lines[0]!r} is not the feed header {'|'.join(head)!r}")
    return [ln for ln in lines[1:] if ln.strip()]


def expected_feed_text(t: str, T: dict) -> str:
    """The committed feed: the zip + repair rules 1-6, then the additions (rule 7)."""
    return feed_text(t, T[t]) + "".join(ln + "\n" for ln in additions_rows(t))


def cmd_feed(a) -> int:
    T, rep = repair(read_original())
    rep["rule7_rows_added"] = {t: len(additions_rows(t)) for t in TABLES if additions_rows(t)}
    bad = []
    for t in TABLES:
        text = expected_feed_text(t, T)
        p = FEED / f"{t}.psv"
        if a.verify:
            if not p.exists() or p.read_text(encoding="utf-8") != text:
                bad.append(f"{t}: committed feed differs from the zip + repair rules + additions")
        else:
            p.write_text(text, encoding="utf-8", newline="\n")
    print(json.dumps({"rows": {t: len(T[t]) + len(additions_rows(t)) for t in TABLES}, "repairs": rep}))
    for b in bad:
        print("FEED DRIFT " + b)
    print(f"FEED {'VERIFY ' if a.verify else ''}{'OK' if not bad else 'FAIL'}")
    return 0 if not bad else 1


def read_feed_text(text: str) -> list:
    lines = text.splitlines()
    head = lines[0].split("|")
    return [dict(zip(head, ln.split("|"))) for ln in lines[1:]]


def read_feed(t: str) -> list:
    return read_feed_text((FEED / f"{t}.psv").read_text(encoding="utf-8"))


# ---------------------------------------------------------------- engine

def engine_path(a) -> str:
    if a.engine:
        return str(Path(a.engine).resolve())
    for c in (ROOT / "dottalkpp" / "bin" / "dottalkpp.exe", ROOT / "dottalkpp" / "bin" / "dottalkpp"):
        if c.exists():
            return str(c)
    raise SystemExit("--engine <dottalkpp binary> is required (no dottalkpp/bin/dottalkpp found)")


def run_engine(a, dts: Path) -> list:
    out = subprocess.run([engine_path(a), "--script", str(dts)], cwd=DATA, stdin=subprocess.DEVNULL,
                         capture_output=True, text=True, encoding="utf-8", errors="replace")
    return (out.stdout + out.stderr).splitlines()


def paths_block() -> list:
    x = OUT.as_posix()
    return [f"SET PATH DBF {x}/dbf", f"SET PATH INDEXES {x}/indexes", f"SET PATH LMDB {x}/lmdb"]


def cmd_build(a) -> int:
    for sub in ("dbf", "indexes", "lmdb", "scripts", "proofs"):
        (OUT / sub).mkdir(parents=True, exist_ok=True)
    expect = {t: len(read_feed(t)) for t in TABLES}
    L = ["* build.dts -- generated by labtalk/house_schema/scripts/house_bundle.py (AIF-200). Do not edit.",
         "SET TALK ON"] + paths_block() + [f"SET PATH TMP {OUT.as_posix()}/dbf", "ECHO HOUSE BUILD BEGIN"]
    for t in TABLES:
        sp = (SCHEMAS / f"{t}.schema.json").as_posix()
        tags = [i["order"][0] for i in ddl(t).get("indexes", [])]
        L += [f"ECHO HOUSE TABLE {t} EXPECT_ROWS {expect[t]}",
              f"DDL VALIDATE {sp} USING {VALIDATOR.as_posix()}",
              f"DDL CREATE DBF X64 {t}.dbf FROM {sp} OVERWRITE EMIT SIDECARS",
              f"USE {t}",
              f"IMPORTSQL FILE {(FEED / (t + '.psv')).as_posix()} TO {t} DELIM PIPE NULL AS \\N",
              "COUNT", "CDX CREATE"] + [f"CDX ADDTAG {g}" for g in tags] + ["BUILDLMDB YES", "USE"]
    L += ["SET PATH TMP tmp", "ECHO HOUSE BUILD END"]
    dts = OUT / "scripts" / "build.dts"
    dts.write_text("\n".join(L) + "\n", encoding="utf-8")
    O = ["* open.dts -- open the 12 LabTalk house schema tables (AIF-200).", "SET TALK ON"] + paths_block()
    for i, t in enumerate(TABLES, 1):
        O += [f"SELECT {i}", f"USE {t}", f"SET ORDER TO TAG {ddl(t)['indexes'][0]['order'][0]}"]
    (OUT / "scripts" / "open.dts").write_text("\n".join(O) + "\n", encoding="utf-8")
    raw = run_engine(a, dts)
    (OUT / "proofs" / "build_transcript.txt").write_text("\n".join(raw) + "\n", encoding="utf-8")
    got, cur, bad = {}, None, []
    for ln in raw:
        m = re.search(r"HOUSE TABLE (\S+) EXPECT_ROWS (\d+)", ln)
        if m:
            cur = m[1]
            continue
        m = re.search(r"Rows imported:\s*(\d+)", ln)
        if m and cur:
            got[cur] = int(m[1])
        if cur and re.search(r"REFUSED|DDL VALIDATE: FAIL|\binvalid\b|error", ln, re.I):
            bad.append(f"{cur}: {ln.strip()}")
    for t in TABLES:
        if got.get(t) != expect[t]:
            bad.append(f"{t}: imported {got.get(t, 'nothing')}, expected {expect[t]}")
    print(f"BUILD {'OK' if not bad else 'FAIL'}: {len(got)} of {len(TABLES)} tables, {sum(got.values())} rows")
    for b in bad[:30]:
        print("  " + b)
    return 0 if not bad else 1


# ---------------------------------------------------------------- SQLSEL load checks

def checks() -> list:
    """(id, sql, expected) from the DDL files: row counts, primary keys, every declared relation."""
    out = []
    for t in TABLES:
        d = ddl(t)
        out.append((f"ROWS.{t}", f"SELECT COUNT(*) FROM {t}", len(read_feed(t))))
        pk = d["x-house"]["primary_key"]
        out.append((f"PK.{t}", f"SELECT COUNT(*) FROM (SELECT {', '.join(pk)} FROM {t} GROUP BY "
                               f"{', '.join(pk)} HAVING COUNT(*) > 1) AS dup", 0))
        for rel in d.get("relations", []):
            p, on = rel["parent_table"], rel["on"][0]
            out.append((f"FK.{rel['name']}",
                        f"SELECT COUNT(*) FROM {t} c WHERE NOT EXISTS (SELECT p.{on['parent']} FROM {p} p "
                        f"WHERE p.{on['parent']} = c.{on['child']})", 0))
    # Controls: the same statement shapes with a known non-zero answer, so a parser or engine that
    # answered 0 to everything cannot pass (a selector that matches nothing reports a clean zero).
    out.append(("CONTROL.orphans", "SELECT COUNT(*) FROM CLASSES c WHERE NOT EXISTS "
                                   "(SELECT p.TID FROM TEACHERS p WHERE p.TID = c.CAP)", len(read_feed("CLASSES"))))
    dup_terms = sum(1 for n in collections.Counter(r["TERM"] for r in read_feed("CLASSES")).values() if n > 1)
    out.append(("CONTROL.duplicates", "SELECT COUNT(*) FROM (SELECT TERM FROM CLASSES GROUP BY TERM "
                                      "HAVING COUNT(*) > 1) AS dup", dup_terms))
    return out


def cmd_check(a) -> int:
    cs = checks()
    L = ["* check.dts -- generated by house_bundle.py (AIF-200): SQLSEL load checks from the DDL files.",
         "SET TALK ON"] + paths_block()
    for i, t in enumerate(TABLES, 1):
        L += [f"SELECT {i}", f"USE {t}"]
    for cid, sql, _ in cs:
        L += [f"ECHO HOUSE CHECK {cid}", f"SQLSEL {sql}"]
    L += ["ECHO HOUSE CHECK END"]
    dts = OUT / "scripts" / "check.dts"
    dts.write_text("\n".join(L) + "\n", encoding="utf-8")
    raw = run_engine(a, dts)
    (OUT / "proofs" / "check_transcript.txt").write_text("\n".join(raw) + "\n", encoding="utf-8")
    seg, cur = collections.defaultdict(list), None
    for ln in raw:
        m = re.search(r"HOUSE CHECK (\S+)", ln)
        if m:
            cur = m[1]
            continue
        if cur:
            seg[cur].append(ln)
    fails = 0
    for cid, sql, want in cs:
        # The answer is the line right after the COUNT(*) header.
        got = None
        for i, ln in enumerate(seg[cid][:-1]):
            if ln.strip().lstrip(". ") == "COUNT(*)" and re.fullmatch(r"\d+", seg[cid][i + 1].strip()):
                got = int(seg[cid][i + 1].strip())
        ok = got == want
        fails += not ok
        print(f"{'PASS' if ok else 'FAIL'}  {cid:<40} want {want:<4} got {got}")
        if not ok:
            for ln in seg[cid][:6]:
                print("        | " + ln)
    print(f"CHECK {'OK' if not fails else 'FAIL'}: {len(cs) - fails} of {len(cs)} pass")
    return 0 if not fails else 1


# ---------------------------------------------------------------- S3: SYSORG mirror

CAMPUS_KEY, CAMPUS_NAME = "org.labtalk", "LabTalk Campus"
INSTANCE_OK = re.compile(r"^[a-z][a-z0-9_]{0,15}$")
ORG_KEY_MAX, ORG_NAME_MAX = 64, 48       # SYSORG.OKEY C(64), SYSORG.NAME C(48)


def sysorg_rows(instance: str) -> list:
    """(key, type, parent, name) in load order: campus, instance, departments, classes."""
    inst = f"{CAMPUS_KEY}.{instance}"
    rows = [(CAMPUS_KEY, "ORGANIZATION", "", CAMPUS_NAME),
            (inst, "ORGANIZATION", CAMPUS_KEY, f"My Community College ({instance})")]
    for d in sorted(read_feed("DEPT"), key=lambda r: r["DEPT_ID"]):
        rows.append((f"{inst}.dept.{d['DEPT_ID'].lower()}", "DEPARTMENT", inst, d["NAME"]))
    course = {c["CID"]: c for c in read_feed("COURSES")}
    for c in sorted(read_feed("CLASSES"), key=lambda r: r["CLS_ID"]):
        co = course[c["CID"]]
        rows.append((f"{inst}.class.{c['CLS_ID'].lower()}", "CLASS",
                     f"{inst}.dept.{co['DEPT_ID'].lower()}", f"{c['CLS_ID']} {co['TITLE']}"))
    return rows


def sysorg_problems(rows: list) -> list:
    bad, seen = [], set()
    for key, _t, parent, name in rows:
        if len(key) > ORG_KEY_MAX:
            bad.append(f"key longer than {ORG_KEY_MAX}: {key}")
        if len(name) > ORG_NAME_MAX:
            bad.append(f"name longer than {ORG_NAME_MAX}: {name}")
        if key in seen:
            bad.append(f"duplicate key: {key}")
        if parent and parent not in seen:
            bad.append(f"parent not added before child: {key} -> {parent}")
        if not re.fullmatch(r"[a-z0-9._-]+", key):
            bad.append(f"key has characters outside [a-z0-9._-]: {key}")
        seen.add(key)
    return bad


def cmd_sysorg(a) -> int:
    inst = a.instance
    if not INSTANCE_OK.match(inst):
        print(f"SYSORG FAIL: --instance must match {INSTANCE_OK.pattern}")
        return 2
    rows = sysorg_rows(inst)
    bad = sysorg_problems(rows)
    if bad:
        for b in bad[:20]:
            print("SYSORG FAIL " + b)
        return 1
    (OUT / "scripts").mkdir(parents=True, exist_ok=True)
    head = ["* generated by labtalk/house_schema/scripts/house_bundle.py sysorg (AIF-200 S3). Do not edit.",
            "* OWNER ONLY. In the REPL: USER LOGIN member.derald, then DOTSCRIPT <this file>.",
            "* Writes SYSORG rows only: no members, no role bindings, no permissions (ruling H-f).",
            "* All people and classes here are fictional."]
    M = head + [f"ECHO HOUSE SYSORG MIRROR BEGIN {inst} EXPECT_ORGS {len(rows)}"]
    for key, t, parent, name in rows:
        M.append(f"USER ORG ADD {key} TYPE {t}" + (f" PARENT {parent}" if parent else "") + f" {name}")
    M += [f"ECHO HOUSE SYSORG MIRROR END {inst}", "USER ORGS"]
    mirror = OUT / "scripts" / f"sysorg_mirror_{inst}.dts"
    mirror.write_text("\n".join(M) + "\n", encoding="utf-8")
    R = head + [f"* Retires (never deletes) {CAMPUS_KEY}.{inst} and everything under it; org.labtalk stays.",
                f"ECHO HOUSE SYSORG RETIRE BEGIN {inst}",
                f"USER ORG RETIRE {CAMPUS_KEY}.{inst} TREE",
                f"ECHO HOUSE SYSORG RETIRE END {inst}", "USER ORGS"]
    retire = OUT / "scripts" / f"sysorg_retire_{inst}.dts"
    retire.write_text("\n".join(R) + "\n", encoding="utf-8")
    n = collections.Counter(t for _k, t, _p, _n in rows)
    print(f"SYSORG OK: {len(rows)} org rows for instance {inst} "
          f"({n['ORGANIZATION']} organization, {n['DEPARTMENT']} department, {n['CLASS']} class)")
    print(f"  mirror: {mirror.relative_to(ROOT).as_posix()}")
    print(f"  retire: {retire.relative_to(ROOT).as_posix()}")
    return 0


# ---------------------------------------------------------------- S4: Moodle sandbox seed

def moodle_names(instance: str) -> dict:
    """Moodle-side names for one instance; the default instance keeps the feed e-mails."""
    up = instance.upper()
    return {
        "course_short": lambda cls: f"{up}-{cls}",
        "student_user": lambda sid: f"{instance}_s{sid}",
        "teacher_user": lambda tid: f"{instance}_t{tid}",
        "student_id": lambda sid: f"house.{instance}.student.{sid}",
        "teacher_id": lambda tid: f"house.{instance}.teacher.{tid}",
        # Moodle refuses two accounts with one e-mail by default; a second instance uses
        # plus-addressing so its copies stay distinct and still .example.
        "email": (lambda e: e) if instance == "mcc" else (lambda e: e.replace("@", f"+{instance}@", 1)),
    }


def csv_text(head: list, rows: list) -> str:
    buf = io.StringIO()
    import csv
    w = csv.writer(buf, lineterminator="\n")
    w.writerow(head)
    w.writerows(rows)
    return buf.getvalue()


def moodle_tables(instance: str) -> dict:
    nm = moodle_names(instance)
    org = {k: (t, p, n) for k, t, p, n in sysorg_rows(instance)}
    cats = [(k, n, p) for k, (t, p, n) in org.items() if t in ("ORGANIZATION", "DEPARTMENT")]
    term = {t["TERM"]: t for t in read_feed("TERMS")}
    courses = []
    for k, (t, parent, name) in org.items():
        if t != "CLASS":
            continue
        cls = k.rsplit(".class.", 1)[1].upper()
        c = next(r for r in read_feed("CLASSES") if r["CLS_ID"] == cls)
        tr = term[c["TERM"]]
        courses.append((nm["course_short"](cls), name, k, parent, tr["START"], tr["END"],
                        f"My Community College (fictional) section {cls}, term {c['TERM']}, "
                        f"days {c['DAYS']} {c['TIME']}, room {c['ROOM']}."))
    enrol = collections.defaultdict(list)                     # username -> [(course, role)]
    for e in read_feed("ENROLL"):
        enrol[nm["student_user"](e["SID"])].append((nm["course_short"](e["CLS_ID"]), "student"))
    for t in read_feed("TASSIGN"):
        enrol[nm["teacher_user"](t["TID"])].append((nm["course_short"](t["CLS_ID"]), "editingteacher"))
    people = []
    for r in read_feed("STUDENTS"):
        u = nm["student_user"](r["SID"])
        people.append((u, r["FNAME"], r["LNAME"], nm["email"](r["EMAIL"]), nm["student_id"](r["SID"])))
    for r in read_feed("TEACHERS"):
        u = nm["teacher_user"](r["TID"])
        people.append((u, r["FNAME"], r["LNAME"], nm["email"](r["EMAIL"]), nm["teacher_id"](r["TID"])))
    width = max(len(v) for v in enrol.values())
    head = ["username", "firstname", "lastname", "email", "idnumber", "auth"]
    for i in range(1, width + 1):
        head += [f"course{i}", f"role{i}"]
    users = []
    for u, f, l, e, idn in people:
        row = [u, f, l, e, idn, "manual"]
        for c, role in sorted(enrol.get(u, [])):
            row += [c, role]
        users.append(row + [""] * (len(head) - len(row)))
    return {"categories": cats, "courses": courses, "users": (head, users), "enrol": enrol}


def cmd_moodle(a) -> int:
    inst = a.instance
    if not INSTANCE_OK.match(inst):
        print(f"MOODLE FAIL: --instance must match {INSTANCE_OK.pattern}")
        return 2
    m = moodle_tables(inst)
    d = OUT / "moodle" / inst
    d.mkdir(parents=True, exist_ok=True)
    (d / "categories.csv").write_text(csv_text(["idnumber", "name", "parent_idnumber"], m["categories"]),
                                      encoding="utf-8")
    (d / "courses.csv").write_text(csv_text(
        ["shortname", "fullname", "idnumber", "category_idnumber", "startdate", "enddate", "summary"],
        m["courses"]), encoding="utf-8")
    head, users = m["users"]
    (d / "users.csv").write_text(csv_text(head, users), encoding="utf-8")
    n_student = sum(1 for v in m["enrol"].values() for _c, r in v if r == "student")
    n_teacher = sum(1 for v in m["enrol"].values() for _c, r in v if r == "editingteacher")
    expect = {"instance": inst, "category_prefix": f"{CAMPUS_KEY}", "course_idnumber_prefix": f"{CAMPUS_KEY}.{inst}.class.",
              "username_prefix": f"{inst}_", "categories": len(m["categories"]), "courses": len(m["courses"]),
              "users": len(users), "student_enrolments": n_student, "teacher_enrolments": n_teacher}
    (d / "expect.json").write_text(json.dumps(expect, indent=1) + "\n", encoding="utf-8")
    print(f"MOODLE OK: instance {inst}: {expect['categories']} categories, {expect['courses']} courses, "
          f"{expect['users']} users, {n_student} student + {n_teacher} teacher enrolments")
    print(f"  files: {d.relative_to(ROOT).as_posix()}/{{categories,courses,users}}.csv, expect.json")
    return 0


# ---------------------------------------------------------------- H-n: named test accounts

ACCOUNT_ROLES = {"TEACHER": "role.teacher", "STUDENT": "role.student"}
MEMBER_KEY_MAX = 64                       # SYSMEMBER.MKEY C(64)


def account_rows(instance: str) -> list:
    """(member_key, role, org_key, house_label) for each person named in accounts/<inst>.psv."""
    p = ACCOUNTS / f"{instance}.psv"
    if not p.exists():
        raise SystemExit(f"no account list for instance {instance}: {p.relative_to(ROOT).as_posix()}")
    lines = p.read_text(encoding="utf-8").splitlines()
    if lines[0] != "KIND|HOUSE_ID|ROLE":
        raise SystemExit(f"{p.name}: header must be KIND|HOUSE_ID|ROLE")
    teachers = {r["TID"]: r for r in read_feed("TEACHERS")}
    students = {r["SID"]: r for r in read_feed("STUDENTS")}
    major_dept = {r["MAJOR"]: r["DEPT_ID"] for r in read_feed("MAJORS")}
    inst = f"{CAMPUS_KEY}.{instance}"
    out = []
    for ln in lines[1:]:
        if not ln.strip():
            continue
        kind, hid, role = ln.split("|")
        if kind == "TEACHER":
            r = teachers[hid]
            key, dept = f"member.labtalk.{instance}.t{hid}", r["DEPT_ID"]
        elif kind == "STUDENT":
            r = students[hid]
            key, dept = f"member.labtalk.{instance}.s{hid}", major_dept[r["MAJOR"]]
        else:
            raise SystemExit(f"{p.name}: KIND must be TEACHER or STUDENT, got {kind!r}")
        out.append((key, role, f"{inst}.dept.{dept.lower()}", f"{kind.lower()} {hid} {r['FNAME']} {r['LNAME']}"))
    return out


def account_problems(rows: list, instance: str) -> list:
    bad, seen = [], set()
    orgs = {k for k, *_ in sysorg_rows(instance)}
    for key, role, org, label in rows:
        kind = label.split()[0].upper()
        if role != ACCOUNT_ROLES[kind]:
            bad.append(f"{key}: a {kind.lower()} takes {ACCOUNT_ROLES[kind]}, not {role}")
        if len(key) > MEMBER_KEY_MAX:
            bad.append(f"key longer than {MEMBER_KEY_MAX}: {key}")
        if key in seen:
            bad.append(f"duplicate member: {key}")
        if org not in orgs:
            bad.append(f"{key}: org {org} is not in the S3 mirror")
        seen.add(key)
    return bad


def shown(p: Path) -> str:
    try:
        return p.relative_to(ROOT).as_posix()
    except ValueError:
        return p.as_posix()


def cmd_accounts(a) -> int:
    inst = a.instance
    if not INSTANCE_OK.match(inst):
        print(f"ACCOUNTS FAIL: --instance must match {INSTANCE_OK.pattern}")
        return 2
    rows = account_rows(inst)
    bad = account_problems(rows, inst)
    if bad:
        for b in bad:
            print("ACCOUNTS FAIL " + b)
        return 1
    (OUT / "scripts").mkdir(parents=True, exist_ok=True)
    head = ["* generated by labtalk/house_schema/scripts/house_bundle.py accounts (ruling H-n). Do not edit.",
            "* OWNER ONLY. In the REPL: USER LOGIN member.derald, then DOTSCRIPT <this file>.",
            "* Test accounts for named fictional house people. No passwords, tokens, invites or e-mail:",
            "* a member cannot log in until the owner runs USER PASSWD <member> for it."]
    A = head + [f"* Needs the S3 mirror first (sysorg_mirror_{inst}.dts) for the department orgs.",
                f"ECHO HOUSE ACCOUNTS ADMIT BEGIN {inst} EXPECT_MEMBERS {len(rows)}"]
    for key, role, org, label in rows:
        A += [f"* {label}", f"USER ADD {key} HUMAN {role}", f"USER ORG BIND {key} TO {org}"]
    A += [f"ECHO HOUSE ACCOUNTS ADMIT END {inst}", "USER LIST"]
    admit = OUT / "scripts" / f"accounts_admit_{inst}.dts"
    admit.write_text("\n".join(A) + "\n", encoding="utf-8")
    R = head[:2] + [f"* Removes the {len(rows)} test members (and their roles, overrides and grants).",
                    f"ECHO HOUSE ACCOUNTS REMOVE BEGIN {inst}"]
    R += [f"USER DELETE {key}" for key, *_ in rows]
    R += [f"ECHO HOUSE ACCOUNTS REMOVE END {inst}", "USER LIST"]
    remove = OUT / "scripts" / f"accounts_remove_{inst}.dts"
    remove.write_text("\n".join(R) + "\n", encoding="utf-8")
    n = collections.Counter(r[1] for r in rows)
    print(f"ACCOUNTS OK: {len(rows)} members for instance {inst} "
          f"({n['role.teacher']} teacher, {n['role.student']} student)")
    print(f"  admit : {shown(admit)}")
    print(f"  remove: {shown(remove)}")
    return 0


def cmd_all(a) -> int:
    a.verify = True
    return cmd_feed(a) or cmd_build(a) or cmd_check(a)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cmd", choices=["feed", "build", "check", "all", "sysorg", "moodle", "accounts"])
    ap.add_argument("--engine", help="dottalkpp binary, run with --script from dottalkpp/data")
    ap.add_argument("--verify", action="store_true", help="feed: compare with the committed feed, write nothing")
    ap.add_argument("--instance", default="mcc",
                    help="sysorg/moodle/accounts: instance name under org.labtalk (default mcc; lowercase, 1-16 chars)")
    a = ap.parse_args()
    return {"feed": cmd_feed, "build": cmd_build, "check": cmd_check, "all": cmd_all,
            "sysorg": cmd_sysorg, "moodle": cmd_moodle, "accounts": cmd_accounts}[a.cmd](a)


if __name__ == "__main__":
    sys.exit(main())
