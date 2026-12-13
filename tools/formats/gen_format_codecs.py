#!/usr/bin/env python3
"""Generate on-disk format codecs and format documentation from format specs.

AIF-186 ruling M-a2, item 1: every binary format the engine writes is described
once, in a machine-readable spec (src/formats/spec/*.json), and the C++ codec
and the reader-facing format chapter are GENERATED from it, so the spec, the
code and the documentation cannot drift. Ruling M-b: every integer is
little-endian on disk, on every host; the codecs are built from the shift-based
primitives in include/xbase/byte_order.hpp and are therefore correct on a
big-endian host (s390x) with no #if.

Outputs, per spec <name>:
    include/xbase/formats/<name>.gen.hpp   decode/encode/read/write per record,
                                           plus static_asserts that tie the
                                           in-memory carrier struct to the spec
    docs/formats/<NAME>_FORMAT.gen.md      the byte table, for people

Usage:
    python tools/formats/gen_format_codecs.py            # write outputs
    python tools/formats/gen_format_codecs.py --check    # exit 1 if any output
                                                         # differs (CTest drift test)
    --root DIR    tree root (default: two levels above this file)

Standard library only, on purpose: CTest runs this with whatever Python 3 CMake
found, which is not the repository venv.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

KINDS = {
    # kind: (width, C++ load expr template, store stmt template)
    "u8":  (1, "p[{o}]", "p[{o}] = static_cast<unsigned char>({v});"),
    "char": (1, "static_cast<char>(p[{o}])", "p[{o}] = static_cast<unsigned char>({v});"),
    "u16": (2, "::xbase::le::load_u16(p + {o})", "::xbase::le::store_u16(p + {o}, {v});"),
    "i16": (2, "::xbase::le::load_i16(p + {o})", "::xbase::le::store_i16(p + {o}, {v});"),
    "u32": (4, "::xbase::le::load_u32(p + {o})", "::xbase::le::store_u32(p + {o}, {v});"),
    "i32": (4, "::xbase::le::load_i32(p + {o})", "::xbase::le::store_i32(p + {o}, {v});"),
    "u64": (8, "::xbase::le::load_u64(p + {o})", "::xbase::le::store_u64(p + {o}, {v});"),
    "i64": (8, "::xbase::le::load_i64(p + {o})", "::xbase::le::store_i64(p + {o}, {v});"),
}
ARRAY_KINDS = {"u8", "char"}   # copied as bytes; any other kind may repeat, element by element


class SpecError(Exception):
    pass


def validate(spec: dict, src: str) -> None:
    for key in ("spec", "version", "namespace", "byte_order", "records"):
        if key not in spec:
            raise SpecError(f"{src}: missing '{key}'")
    if spec["byte_order"] != "little":
        raise SpecError(f"{src}: byte_order must be 'little' (ruling M-b)")
    for rec in spec["records"]:
        name, size = rec["name"], rec["size"]
        at = 0
        for f in rec["fields"]:
            kind = f["kind"]
            if kind not in KINDS:
                raise SpecError(f"{src}: {name}.{f['name']}: unknown kind {kind!r}")
            count = f.get("count", 1)
            if f["offset"] != at:
                raise SpecError(
                    f"{src}: {name}.{f['name']}: offset {f['offset']} but the "
                    f"previous field ends at {at} (gaps and overlaps are refused; "
                    f"name every byte)")
            at += KINDS[kind][0] * count
        if at != size:
            raise SpecError(f"{src}: {name}: fields cover {at} bytes, size is {size}")


def gen_header(spec: dict, spec_rel: str) -> str:
    ns = spec["namespace"]
    out: list[str] = []
    w = out.append
    # The @dottalk.file contract header comes first, as on every C++ file in the
    # tree (tools/selfdoc/audit_contracts.py; the weekly contract audit FAILs a
    # file without it). It is emitted here so a regeneration keeps it.
    hdr = spec.get("header", "")
    subsystem = hdr.split("/", 1)[0] if "/" in hdr else "xbase"
    w("// @dottalk.file v1")
    w(f"// subsystem: {subsystem}")
    w("// layer: header")
    w(f"// owns: format codec '{spec['spec']}' (generated from {spec_rel})")
    w("// project: project.x64base.runtime")
    w("// lane: AIF-186")
    w("// owner: member.derald")
    w("// status: supported")
    w("")
    w("// GENERATED FILE -- DO NOT EDIT.")
    w(f"// Source: {spec_rel} (spec '{spec['spec']}', version {spec['version']})")
    w("// Generator: tools/formats/gen_format_codecs.py; drift is a CTest failure.")
    w("//")
    w(f"// {spec.get('title', '')}")
    w(f"// {spec.get('ruling', '')}")
    w("//")
    w(f"// Include {spec.get('header', 'the carrier header')}, not this file: it is")
    w("// included from there, after the carrier structs are declared.")
    w("#pragma once")
    w("")
    w("#include <cstddef>")
    w("#include <cstdint>")
    w("#include <cstring>")
    w("#include <istream>")
    w("#include <ostream>")
    if any(f.get("count", 1) != 1 and f["kind"] not in ARRAY_KINDS
           for rec in spec["records"] for f in rec["fields"]):
        w("#include <type_traits>")
    w("")
    w('#include "xbase/byte_order.hpp"')
    w("")
    w(f"namespace {ns}::disk {{")
    w("")
    for rec in spec["records"]:
        name, size = rec["name"], rec["size"]
        T = f"::{ns}::{name}"
        w(f"// ---- {name} ({size} bytes): {rec.get('doc', '')}")
        w(f"inline constexpr std::size_t k{name}Size = {size};")
        w(f'static_assert(sizeof({T}) == {size}, "{name}: carrier size differs from the spec");')
        for f in rec["fields"]:
            w(f'static_assert(offsetof({T}, {f["name"]}) == {f["offset"]}, '
              f'"{name}.{f["name"]}: carrier offset differs from the spec");')
        w("")
        w(f"inline void decode(const unsigned char* p, {T}& r) noexcept")
        w("{")
        for f in rec["fields"]:
            kind, o, count = f["kind"], f["offset"], f.get("count", 1)
            if count != 1 and kind in ARRAY_KINDS:
                w(f"    std::memcpy(r.{f['name']}, p + {o}, {count});")
            elif count != 1:
                width = KINDS[kind][0]
                load = KINDS[kind][1].format(o=f"{o} + {width} * i")
                w(f"    for (std::size_t i = 0; i < {count}; ++i)")
                w(f"        r.{f['name']}[i] = static_cast<std::remove_reference_t<decltype(r.{f['name']}[i])>>({load});")
            else:
                load = KINDS[kind][1].format(o=o)
                w(f"    r.{f['name']} = static_cast<decltype(r.{f['name']})>({load});")
        w("}")
        w("")
        w(f"inline void encode(const {T}& r, unsigned char* p) noexcept")
        w("{")
        for f in rec["fields"]:
            kind, o, count = f["kind"], f["offset"], f.get("count", 1)
            if count != 1 and kind in ARRAY_KINDS:
                w(f"    std::memcpy(p + {o}, r.{f['name']}, {count});")
            elif count != 1:
                width = KINDS[kind][0]
                w(f"    for (std::size_t i = 0; i < {count}; ++i)")
                w("        " + KINDS[kind][2].format(o=f"{o} + {width} * i", v=f"r.{f['name']}[i]"))
            else:
                w("    " + KINDS[kind][2].format(o=o, v=f"r.{f['name']}"))
        w("}")
        w("")
        w(f"inline bool read(std::istream& in, {T}& r)")
        w("{")
        w(f"    unsigned char b[{size}];")
        w(f"    if (!in.read(reinterpret_cast<char*>(b), {size})) return false;")
        w("    decode(b, r);")
        w("    return true;")
        w("}")
        w("")
        w(f"inline bool write(std::ostream& out, const {T}& r)")
        w("{")
        w(f"    unsigned char b[{size}];")
        w("    encode(r, b);")
        w(f"    return static_cast<bool>(out.write(reinterpret_cast<const char*>(b), {size}));")
        w("}")
        w("")
    w(f"}} // namespace {ns}::disk")
    return "\n".join(out) + "\n"


def gen_doc(spec: dict, spec_rel: str) -> str:
    out: list[str] = []
    w = out.append
    w(f"# {spec.get('title', spec['spec'])}")
    w("")
    w(f"GENERATED from `{spec_rel}` (spec version {spec['version']}) by")
    w("`tools/formats/gen_format_codecs.py`. Do not edit; edit the spec and")
    w("regenerate. The C++ codec is generated from the same spec.")
    w("")
    w(f"Byte order: **{spec['byte_order']}-endian**, on every host. {spec.get('ruling', '')}")
    w("")
    for n in spec.get("notes", []):
        w(f"- {n}")
    w("")
    width_word = {1: "1", 2: "2", 4: "4", 8: "8"}
    for rec in spec["records"]:
        w(f"## {rec['name']} ({rec['size']} bytes)")
        w("")
        if rec.get("doc"):
            w(rec["doc"])
            w("")
        w("| Offset | Width | Kind | Field | Meaning |")
        w("|---:|---:|---|---|---|")
        for f in rec["fields"]:
            count = f.get("count", 1)
            width = KINDS[f["kind"]][0] * count
            kind = f["kind"] + (f"[{count}]" if count != 1 else "")
            if f["kind"] in ("u16", "i16", "u32", "i32", "u64", "i64"):
                kind += " LE"
            w(f"| {f['offset']} | {width_word.get(width, str(width))} | {kind} | "
              f"`{f['name']}` | {f.get('doc', '')} |")
        w("")
    return "\n".join(out)


def outputs_for(root: Path, spec_path: Path) -> dict[Path, str]:
    spec = json.loads(spec_path.read_text(encoding="utf-8"))
    rel = spec_path.relative_to(root).as_posix()
    validate(spec, rel)
    name = spec["spec"]
    return {
        root / "include" / "xbase" / "formats" / f"{name}.gen.hpp": gen_header(spec, rel),
        root / "docs" / "formats" / f"{name.upper()}_FORMAT.gen.md": gen_doc(spec, rel),
    }


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--root", default=str(Path(__file__).resolve().parents[2]))
    args = ap.parse_args(argv)
    root = Path(args.root).resolve()
    specs = sorted((root / "src" / "formats" / "spec").glob("*.json"))
    if not specs:
        print("gen_format_codecs: no specs found", file=sys.stderr)
        return 2
    stale = []
    try:
        for sp in specs:
            for path, text in outputs_for(root, sp).items():
                cur = path.read_text(encoding="utf-8") if path.exists() else None
                if cur == text:
                    continue
                if args.check:
                    stale.append(path.relative_to(root).as_posix())
                else:
                    path.parent.mkdir(parents=True, exist_ok=True)
                    path.write_text(text, encoding="utf-8", newline="\n")
                    print(f"wrote {path.relative_to(root).as_posix()}")
    except SpecError as e:
        print(f"gen_format_codecs: SPEC ERROR: {e}", file=sys.stderr)
        return 2
    if stale:
        print("gen_format_codecs: DRIFT -- regenerate with "
              "`python tools/formats/gen_format_codecs.py`:", file=sys.stderr)
        for s in stale:
            print(f"  {s}", file=sys.stderr)
        return 1
    if args.check:
        print(f"gen_format_codecs: PASS ({len(specs)} spec(s), outputs current)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
