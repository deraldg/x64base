# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: proof that the student app's table definitions still follow the LabTalk house schema
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
"""The student app's tables against their source (no engine needed).

dottalkpp/data/systems/student_app/tables holds labtalk/house_schema's tables
with a number key in front and the code declared unique. This says when the two
drift apart, when a row in the feed would repeat a code, and when a caption file
or the build script misses a table.
"""
import csv
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
APP = ROOT / "dottalkpp/data/systems/student_app"
HOUSE = ROOT / "labtalk/house_schema"
OWN_NUMBERS = {"STUDENTS": "SID", "TEACHERS": "TID", "ENROLL": "ENR_ID"}   # the launcher declares these keys
FIXED = {"D": 8, "L": 1, "M": 8}   # a schema may leave these lengths out
failures = 0


def check(ok, what):
    global failures
    print(("PASS " if ok else "FAIL ") + what)
    failures += 0 if ok else 1


def shape(field):
    return field["name"], field["type"], field.get("length") or FIXED.get(field["type"]), field.get("decimals", 0)


def load(path):
    return json.loads(path.read_text(encoding="utf-8"))


houses = {p.name.split(".")[0]: load(p) for p in sorted((HOUSE / "schemas").glob("*.schema.json"))}
ours = {p.name.split(".")[0]: load(p) for p in sorted((APP / "tables").glob("*.schema.json"))}
script = (APP / "tables/student_app_tables.dts").read_text(encoding="utf-8")
check(len(ours) == 12 and set(ours) <= set(houses), f"twelve tables, all from the house schema: {len(ours)}")
with (ROOT / "dottalkpp/data/apps/HOUSE_Apps.csv").open(encoding="utf-8", newline="") as f:
    for row in csv.DictReader(f):
        if row["Folder"] == "systems/student_app":
            check(set(row["Table_List"].split()) == set(ours), f"row {row['App_ID']} lists the same tables")

for table, schema in ours.items():
    fields = [shape(f) for f in schema["fields"]]
    key = schema.get("primary_key", [])
    want = [shape(f) for f in houses[table]["fields"]]
    if table in OWN_NUMBERS:
        check(not key and any(f[0] == OWN_NUMBERS[table] and f[1] == "N" for f in fields),
              f"{table}: its rows bring their own number, {OWN_NUMBERS[table]}")
        own = [f for f in fields if f not in want]
        check(all(f[1] == "M" for f in own) and [f for f in fields if f in want] == want, f"{table}: the house fields")
    else:
        check(key == [fields[0][0]] and fields[0][1] == "N", f"{table}: the first field is the number key {key}")
        check(fields[1:] == want, f"{table}: then the house fields")
        check(len(schema.get("keys", [])) >= 1, f"{table}: a unique code")
    with (HOUSE / f"feed/{table}.psv").open(encoding="utf-8", newline="") as f:
        rows = list(csv.DictReader(f, delimiter="|"))
    for unique in schema.get("keys", []):
        values = [tuple(r[n].strip() for n in unique["fields"]) for r in rows]
        check(len(set(values)) == len(values) and all(all(v) for v in values),
              f"{table}: {'+'.join(unique['fields'])} is filled and never repeats in {len(values)} rows")
    links = {(r["parent_table"], r["on"][0]["parent"], r["on"][0]["child"]) for r in schema.get("relations", [])}
    check(links == {(r["parent_table"], r["on"][0]["parent"], r["on"][0]["child"]) for r in houses[table]["relations"]}
          and all(r.get("enforce") == "HARD" for r in schema.get("relations", [])),
          f"{table}: the house relations, checked by the app ({len(links)})")
    for parent, there, here in sorted(links):
        with (HOUSE / f"feed/{parent}.psv").open(encoding="utf-8", newline="") as f:
            known = {r[there].strip() for r in csv.DictReader(f, delimiter="|")}
        lost = {r[here].strip() for r in rows} - known - {""}
        check(not lost, f"{table}.{here}: every value is in {parent} {sorted(lost)[:3]}")
    shown = [shape(f) for f in load(APP / f"display/{table}.display.json")["fields"]]
    check(all(f in fields for f in shown) and fields[0] in shown, f"{table}: its captions name its fields")
    check(f"{table}.dbf FROM systems/student_app/tables/{table}.schema.json" in script and f"feed/{table}.psv" in script,
          f"{table}: the script builds it")

print(f"{'FAIL' if failures else 'PASS'} student_app_tables_test ({failures} failure(s))")
sys.exit(1 if failures else 0)
