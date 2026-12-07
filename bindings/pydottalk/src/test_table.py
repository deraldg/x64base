# @dottalk.file v1
# subsystem: bindings
# layer: test
# owns: a read-only smoke of the Table wrapper against sandbox STUDENTS.dbf
# project: project.x64base.runtime
# lane: AIF-119
# owner: member.derald
# status: candidate
# entry: python bindings/pydottalk/src/test_table.py
# invoked_by: manual
from pathlib import Path

from table import Table

repo_root = Path(__file__).resolve().parents[3]
t = Table(str(repo_root / "dottalkpp" / "data" / "dbf" / "sandbox" / "STUDENTS.dbf"))
t.open()

print("fields:", t.field_names())
print("count :", t.rec_count())

t.top()
print("first :", t.read())

t.skip(1)
print("next  :", t.read())

print("iter sample:")
for r in t.records(limit=3):
    print(" ", r)

t.close()
