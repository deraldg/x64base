# dev-41 runtime probe for the pydottalk module. Evidence tool, not product.
# Run with -I so PYTHONPATH, user site and the script/cwd directory are NOT on
# sys.path; the ONLY extra path is the one given with --module-dir. That is what
# stops bindings/pydottalk/ (no __init__.py) from importing as an empty
# namespace package and faking a pass.
#
#   python -I pydottalk_runtime_probe.py --module-dir build-pydottalk\python import
#   python -I pydottalk_runtime_probe.py --module-dir build-pydottalk\python api
#   python -I pydottalk_runtime_probe.py --module-dir build-pydottalk\python read <dbf> [<dbf>...]
#   python -I pydottalk_runtime_probe.py --module-dir bindings namespace
import argparse
import os
import sys


def load(module_dir):
    sys.path.insert(0, os.path.abspath(module_dir))
    import pydottalk
    return pydottalk


def cmd_import(m):
    print("python      :", sys.version.split()[0], sys.executable)
    print("sys.path[0] :", sys.path[0])
    print("module      :", m)
    print("__file__    :", getattr(m, "__file__", None))
    print("version()   :", m.version())
    print("HAVE_XBASE  :", getattr(m, "HAVE_XBASE", None))
    print("ping()      :", m.ping())
    print("Dbf is xbase.DbArea:", m.Dbf is m.xbase.DbArea)


def public(obj):
    return [n for n in dir(obj) if not n.startswith("_")]


def cmd_api(m):
    print("dir(pydottalk):", public(m))
    print("dir(pydottalk.xbase):", public(m.xbase))
    print("MemoKind members:", list(m.xbase.MemoKind.__members__))
    print()
    print("pydottalk.xbase.DbArea -- pybind11 signatures (first docstring line):")
    for n in public(m.xbase.DbArea):
        doc = (getattr(m.xbase.DbArea, n).__doc__ or "").strip().splitlines()
        print("  %-16s %s" % (n, doc[0] if doc else ""))
    print()
    for n in ("version", "ping", "list_dbf"):
        print("  %-16s %s" % (n, (getattr(m, n).__doc__ or "").strip().splitlines()[0]))


def cmd_read(m, paths):
    for p in paths:
        print("=== open:", p)
        a = m.Dbf()
        a.open(p)
        try:
            print("is_open     :", a.is_open())
            print("version_byte: 0x%02X" % a.version_byte())
            print("logical_name:", a.logical_name())
            print("memo_kind   :", a.memo_kind(), " memo_path:", repr(a.memo_path()))
            print("rec_count   :", a.rec_count(), " rec_length:", a.rec_length())
            print("field_count :", a.field_count())
            for f in a.fields():
                print("  %-11s %s %3d %d" % (f["name"], f["type"], f["length"], f["decimals"]))
            a.top()
            for _ in range(3):
                print("recno %-4d deleted=%s %s" % (a.recno(), a.is_deleted(), a.read_record()))
                a.skip(1)
                if a.eof():
                    break
        finally:
            a.close()
        print("is_open after close:", a.is_open())


def cmd_namespace(m):
    print("module      :", m)
    print("__file__    :", getattr(m, "__file__", None))
    print("__path__    :", list(getattr(m, "__path__", [])))
    print("has version:", hasattr(m, "version"), " has Dbf:", hasattr(m, "Dbf"))
    print("RED: this import 'succeeded' with no extension module at all")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--module-dir", required=True)
    ap.add_argument("mode", choices=["import", "api", "read", "namespace"])
    ap.add_argument("paths", nargs="*")
    a = ap.parse_args()
    m = load(a.module_dir)
    {"import": lambda: cmd_import(m), "api": lambda: cmd_api(m),
     "read": lambda: cmd_read(m, a.paths), "namespace": lambda: cmd_namespace(m)}[a.mode]()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
