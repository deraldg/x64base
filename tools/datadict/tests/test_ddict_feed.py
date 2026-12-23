from __future__ import annotations
import copy
import csv
import importlib.util
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tools.datadict.catalog import ddict_feed as feed
from tools.fullstack_docs.build_ddict_website_candidate import build as website_build
from tools.manualgen.manualgen_lib.harvest import inventory_harvest


def built(windows: str, linux: str) -> Path:
    """The MSVC Release build is the reference; a Linux build/core also runs these."""
    path = ROOT / windows
    return path if path.exists() or os.name == "nt" else ROOT / linux


class NativeFeedTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.exe = built("build/src/Release/ddict_export.exe", "build/core/src/ddict_export")
        test = built("build/src/tests/Release/dottalkpp_ddict_catalog_view_test.exe",
                     "build/core/src/tests/dottalkpp_ddict_catalog_view_test")
        result = subprocess.run([str(test)], capture_output=True, text=True, check=True)
        cls.fixture = Path(re.search(r"^FIXTURES (.+)$", result.stdout, re.M).group(1).strip())
        if cls.fixture.resolve().parent not in (ROOT / "build/ddict-dogfood", ROOT / "build/core/ddict-dogfood"):
            raise ValueError("Unexpected native fixture location")

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="ddict-feed-test-", dir=ROOT / "build")
        self.base = Path(self.temp.name).resolve()
        if not self.base.is_relative_to(ROOT / "build"):
            raise ValueError("Test path escapes build")
        self.catalog = self.base / "catalog"
        shutil.copytree(self.fixture / "command_home/data/datadict", self.catalog)
        shutil.copyfile(self.fixture / "command_memo_saved.dtx", self.catalog / "DATA_DICTIONARY_OBJECT_ATTRIBUTES.dtx")
        self.out = self.base / "feed"

    def tearDown(self):
        self.temp.cleanup()

    def make_feed(self):
        return feed.build(ROOT, self.exe, self.catalog, self.out)

    def test_native_long_names_memo_and_read_only(self):
        before = feed.snapshot(self.catalog)
        result = self.make_feed()
        self.assertEqual(result["status"], "READY")
        self.assertEqual(before, feed.snapshot(self.catalog))
        data = json.loads((self.out / "DDICT_NATIVE.json").read_text())
        # The long-name set is the dictionary (DQ-0097): the older DDOBJECT row of
        # this fixture is not in the feed, only the long-name one is.
        self.assertEqual(["X64"], [r["_DD_FAMILY"] for r in data["tables"]["DDOBJECT"]])
        attr = data["tables"]["DDATTR"][0]
        self.assertEqual("RESOLVED", attr["_DD_MEMO_STATE:CATALOG_ATTRIBUTE_DETAIL"])
        self.assertIn("Native x64base dogfood memo", attr["CATALOG_ATTRIBUTE_DETAIL"])
        self.assertIn("A_VERY_LONG_COMMAND_SURFACE_NAME", (self.out / "dictionary.md").read_text())
        self.assertEqual(4, result["identity_count"])

    def test_missing_memo_stays_explicit(self):
        memo = self.catalog / "DATA_DICTIONARY_OBJECT_ATTRIBUTES.dtx"
        memo.unlink()
        result = self.make_feed()
        self.assertEqual("REVIEW", result["status"])
        self.assertFalse(memo.exists())
        self.assertIn("UNAVAILABLE", (self.out / "DDICT_NATIVE.json").read_text())

    def test_every_diagnostic_gets_a_blocking_disposition(self):
        diagnostics = [
            "DATA_DICTIONARY_RUNS: RUN_DETAIL_TEXT: MemoStore: memo object not found or unreadable (cells=2)",
            "DATA_DICTIONARY_OBJECT_ATTRIBUTES: CATALOG_ATTRIBUTE_DETAIL: invalid space-filled x64 memo link (cells=126)",
            "DATA_DICTIONARY_RELATION_EDGES: unresolved target x64:OBJ_123",
        ]
        rows = feed.diagnostic_disposition(diagnostics)
        self.assertEqual(3, len(rows))
        self.assertEqual({"MEMO_PAYLOAD_UNAVAILABLE", "MEMO_LINK_INVALID", "RELATION_ENDPOINT_UNRESOLVED"}, {r["category"] for r in rows})
        self.assertTrue(all(r["severity"] == "BLOCKS_READY" and not r["auto_fix"] for r in rows))
        self.assertEqual(128, sum(r["affected_cells"] for r in rows))

    def test_unknown_diagnostic_fails_build(self):
        rows = feed.diagnostic_disposition(["DDOBJECT: unexpected reader condition"])
        self.assertEqual("UNCLASSIFIED", rows[0]["category"])

    def test_files_the_exporter_never_reads_are_ignored(self):
        self.make_feed()
        (self.catalog / "new-file.txt").write_text("not an exporter input")
        (self.catalog / "DDOBJECT.dbt").write_bytes(b"legacy memo the exporter never opens")
        backup = self.catalog / "datadict_backups"
        backup.mkdir()
        (backup / "DDOBJECT.dbf").write_bytes(b"nested copy")
        self.assertEqual("FULLY_VERIFIED", feed.validate_bundle(self.out, ROOT)["source_state"])

    def test_new_exporter_input_fails_strict_check(self):
        self.make_feed()
        names = {p.name.upper() for p in self.catalog.iterdir()}
        absent = sorted(n for n in feed.EXPORTER_INPUTS if n not in names)
        self.assertTrue(absent, "fixture already holds every exporter input")
        (self.catalog / absent[0]).write_bytes(b"appeared after the build")
        with self.assertRaisesRegex(ValueError, "exporter input appeared"):
            feed.validate_bundle(self.out, ROOT)
        # ...but the committed feed itself still verifies by its own hashes.
        self.assertEqual("SNAPSHOT_ONLY", feed.verify_committed(self.out, ROOT)["source_state"])

    def test_mtime_change_passes(self):
        self.make_feed()
        for path in self.catalog.iterdir():
            if path.is_file():
                os.utime(path, ns=(1_000_000_000, 1_000_000_000))
        self.assertEqual("FULLY_VERIFIED", feed.validate_bundle(self.out, ROOT)["source_state"])
        manifest = json.loads((self.out / "DDICT_MANIFEST.json").read_text(encoding="utf-8"))
        self.assertTrue(all("mtime_ns" not in e for e in manifest["source_files"]))
        self.assertEqual("informational", manifest["binary"]["role"])

    def test_committed_feed_verifies_without_catalog_or_binary(self):
        self.make_feed()
        manifest_path = self.out / "DDICT_MANIFEST.json"
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        manifest["binary"]["sha256"] = "0" * 64   # another machine's exporter build
        manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8", newline="\n")
        self.assertEqual("FULLY_VERIFIED", feed.validate_bundle(self.out, ROOT)["source_state"])
        shutil.rmtree(self.catalog)          # a clone without this catalog
        result = feed.verify_committed(self.out, ROOT)
        self.assertEqual("SNAPSHOT_ONLY", result["source_state"])
        self.assertEqual(feed.sha(manifest_path), result["manifest_sha256"])
        with self.assertRaisesRegex(ValueError, "Artifact hash mismatch"):
            (self.out / "dictionary.html").write_text("tampered", encoding="utf-8")
            feed.verify_committed(self.out, ROOT)

    def test_exporter_input_list_matches_cpp_bindings(self):
        src = (ROOT / "src/datadict/ddict_catalog_view.cpp").read_text(encoding="utf-8")
        names = set()
        for legacy, extended in re.findall(r'\{"(DD[A-Z]+)", "([A-Z_]*)", "[A-Z]+ID"', src):
            names.update(n for n in (legacy, extended) if n)
        self.assertEqual(set(feed.EXPORTER_TABLES), names)

    def test_changed_bytes_same_size_fail(self):
        self.make_feed()
        path = self.catalog / "DDOBJECT.dbf"
        raw = bytearray(path.read_bytes()); raw[-2] ^= 1; path.write_bytes(raw)
        with self.assertRaisesRegex(ValueError, "Stale catalog"):
            feed.validate_bundle(self.out, ROOT)

    def test_tampered_artifact_fails(self):
        self.make_feed()
        (self.out / "dictionary.md").write_text("forged output")
        with self.assertRaisesRegex(ValueError, "hash mismatch"):
            feed.validate_bundle(self.out, ROOT)

    def test_duplicate_identity_fails(self):
        self.make_feed()
        data = json.loads((self.out / "DDICT_NATIVE.json").read_text())
        data["tables"]["DDOBJECT"].append(copy.deepcopy(data["tables"]["DDOBJECT"][0]))
        with self.assertRaisesRegex(ValueError, "duplicate dictionary identity"):
            feed.validate_native(data)

    def test_reference_collision_is_review_not_collapse(self):
        self.make_feed()
        data = json.loads((self.out / "DDICT_NATIVE.json").read_text())
        rows = data["tables"]["DDOBJECT"]
        rows.append({**rows[0], "OBJID": "x64:SECOND", "_DD_ID": "SECOND"})
        for row in rows:
            row.update(OBJTYPE="COMMAND", NAME="set  order")
        mapping = feed.crosswalk(data)
        matches = [m for m in mapping if m["reference_key"] == "CMD:SET ORDER"]
        self.assertEqual(2, len(matches))
        self.assertTrue(all(m["mapping_state"] == "AMBIGUOUS_REFERENCE_REVIEW" for m in matches))
        self.assertEqual("REVIEW", feed.feed_status(data, mapping))

    def test_argument_kind_prevents_collision(self):
        a = feed.reference_key("ARGUMENT", "path", "set", "command", "keyword")
        b = feed.reference_key("ARGUMENT", "path", "set", "command", "placeholder")
        self.assertEqual("ARG:COMMAND:SET:KEYWORD:PATH", a)
        self.assertNotEqual(a, b)
        self.assertEqual("", feed.reference_key("COMMAND_SURFACE", "SET"))

    def test_output_cannot_overwrite_or_touch_live_data(self):
        self.make_feed()
        with self.assertRaisesRegex(ValueError, "overwrite refused"):
            self.make_feed()
        with self.assertRaisesRegex(ValueError, "live data"):
            feed.build(ROOT, self.exe, self.catalog, ROOT / "dottalkpp/data/forbidden-feed")

    def test_manualgen_companion_and_website_candidate(self):
        self.make_feed()
        paths = SimpleNamespace(repo_root=ROOT, harvest_workspace=str(self.out), manualgen_root=ROOT / "docs/manuals/developer/manualgen")
        self.assertEqual("READY", inventory_harvest(paths)["dictionary"]["status"])
        pointer = self.base / "pointer.json"
        pointer.write_text(json.dumps({"workspace": self.out.relative_to(ROOT).as_posix(), "manifest_sha256": feed.sha(self.out / "DDICT_MANIFEST.json")}))
        packet = website_build(ROOT, pointer, self.base / "site-candidate")
        self.assertFalse(packet["publishable"])
        self.assertEqual("CANDIDATE", packet["acceptance"])
        self.assertEqual("READY", feed.validate_bundle(self.base / "site-candidate", ROOT)["status"])
        (self.out / "dictionary.md").write_text("stale")
        self.assertEqual("FAIL", inventory_harvest(paths)["dictionary"]["status"])

    def test_manual_recipe_is_actually_rendered(self):
        spec = importlib.util.spec_from_file_location("ddict_assembler_test", ROOT / "tools/manualgen/assemble_manual.py")
        mod = importlib.util.module_from_spec(spec); spec.loader.exec_module(mod)
        import yaml
        manifest = yaml.safe_load((ROOT / "tools/manualgen/manual_assembly_manifest.yaml").read_text(encoding="utf-8"))
        part = next(p for p in manifest["parts"] if p["id"] == "art-ddict-recipes")
        rendered = mod.render_part(part, {"output_dir": self.base})
        self.assertIn("Data dictionary and metadata recipe book", rendered)
        self.assertIn("DDICT_MANIFEST", rendered)
        for target in re.findall(r"\]\(([^)]+)\)", rendered):
            if not re.match(r"^[A-Za-z]+:", target):
                self.assertTrue((self.base / target.split('#')[0]).exists(), target)

    def test_portal_opens_only_current_validated_feed(self):
        self.make_feed()
        pointer = self.base / "portal-pointer.json"
        pointer.write_text(json.dumps({"workspace": self.out.relative_to(ROOT).as_posix(), "manifest_sha256": feed.sha(self.out / "DDICT_MANIFEST.json")}))
        spec = importlib.util.spec_from_file_location("ddict_portal_test", ROOT / "labtalk/portal/labtalk_portal.py")
        mod = importlib.util.module_from_spec(spec)
        sys.modules[spec.name] = mod
        spec.loader.exec_module(mod)
        item = mod.PortalItem("portal.docs", "Docs", "doc.ddict.feed", "Dictionary", "ddict_feed", {"path": str(pointer)})
        self.assertEqual(self.out / "dictionary.html", mod.first_openable_path(item))
        # A file the exporter never reads no longer makes the feed stale
        # (owner ruling 2026-12-07); a changed exporter input still does.
        (self.catalog / "change.txt").write_text("new member")
        self.assertEqual(self.out / "dictionary.html", mod.first_openable_path(item))
        path = self.catalog / "DDOBJECT.dbf"
        raw = bytearray(path.read_bytes()); raw[-2] ^= 1; path.write_bytes(raw)
        self.assertIsNone(mod.first_openable_path(item))
        self.assertIn("stale", mod.ddict_feed_status(item)[1].lower())

    def test_portal_clone_mode_is_snapshot_only(self):
        self.make_feed()
        pointer = self.base / "portal-pointer-clone.json"
        pointer.write_text(json.dumps({"workspace": self.out.relative_to(ROOT).as_posix(), "manifest_sha256": feed.sha(self.out / "DDICT_MANIFEST.json")}))
        shutil.rmtree(self.catalog)
        spec = importlib.util.spec_from_file_location("ddict_portal_clone_test", ROOT / "labtalk/portal/labtalk_portal.py")
        mod = importlib.util.module_from_spec(spec)
        sys.modules[spec.name] = mod
        spec.loader.exec_module(mod)
        item = mod.PortalItem("portal.docs", "Docs", "doc.ddict.feed", "Dictionary", "ddict_feed", {"path": str(pointer)})
        self.assertEqual(self.out / "dictionary.html", mod.first_openable_path(item))
        self.assertIn("SNAPSHOT_ONLY", mod.ddict_feed_status(item)[1])

    def test_fullstack_preflight_never_accepts_snapshot_only(self):
        from tools.fullstack_docs.docpush_preflight import check_ddict_feed
        self.make_feed()
        pointer = self.base / "preflight-no-source.json"
        pointer.write_text(json.dumps({"workspace": self.out.relative_to(ROOT).as_posix(), "manifest_sha256": feed.sha(self.out / "DDICT_MANIFEST.json")}))
        shutil.rmtree(self.catalog)
        self.assertEqual("FAIL", check_ddict_feed(ROOT, pointer)["status"])

    def test_fullstack_preflight_rejects_stale_pointer(self):
        from tools.fullstack_docs.docpush_preflight import check_ddict_feed
        self.make_feed()
        pointer = self.base / "preflight-pointer.json"
        selected = {"workspace": self.out.relative_to(ROOT).as_posix(), "manifest_sha256": feed.sha(self.out / "DDICT_MANIFEST.json")}
        pointer.write_text(json.dumps(selected))
        self.assertEqual("READY", check_ddict_feed(ROOT, pointer)["status"])
        selected["manifest_sha256"] = "0" * 64
        pointer.write_text(json.dumps(selected))
        self.assertEqual("FAIL", check_ddict_feed(ROOT, pointer)["status"])

    def test_syscmd_export_honors_both_registry_and_contract_roots(self):
        workspace = self.base / "source-scope"
        for folder, name in (("selected", "SCOPE_ALLOWED"), ("excluded", "SCOPE_EXCLUDED")):
            directory = workspace / "src" / folder
            directory.mkdir(parents=True)
            (directory / "command.cpp").write_text(
                f'// @dottalk.usage v1\n// command: {name}\n// status: supported\n// noargs: usage\n// usage:\n//   {name}\n// @dottalk.end\nregistry().add("{name}", &cmd_{name});\n')
        def emit(roots, suffix):
            output = self.base / (suffix + ".csv")
            # Relative fixture workspace avoids the collector's existing
            # absolute /build/ exclusion (the fixture itself lives in build).
            args = [str(ROOT / "build/Release/metacollect.exe"), ".", "--no-source", "--syscmd-import-out", str(output)]
            for source in roots:
                args += ["--source-root", source]
            subprocess.run(args, cwd=workspace, capture_output=True, check=True)
            with output.open(newline="", encoding="utf-8") as stream:
                return {r["CAN_NAME"] for r in csv.DictReader(stream)}
        self.assertEqual({"SCOPE_ALLOWED"}, emit(["src/selected"], "one-root"))
        self.assertEqual({"SCOPE_ALLOWED", "SCOPE_EXCLUDED"}, emit(["src/selected", "src/excluded"], "two-roots"))


class TextHashLineEndingTests(unittest.TestCase):
    """A CRLF working copy of a tracked LF file hashes as git stores it (2026-12-19).

    Needs no native build: it covers ddict_feed.text_sha and the strict
    producer check that called two unchanged producers stale.
    """

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="ddict-eol-test-")
        self.base = Path(self.temp.name)

    def tearDown(self):
        self.temp.cleanup()

    def write(self, name, data):
        path = self.base / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        return path

    def test_crlf_copy_hashes_like_the_lf_blob(self):
        lf = self.write("lf.cpp", b"int a;\nint b;\n")
        crlf = self.write("crlf.cpp", b"int a;\r\nint b;\r\n")
        self.assertEqual(feed.text_sha(lf), feed.text_sha(crlf))
        self.assertEqual(feed.text_sha(lf), feed.sha(lf))
        self.assertNotEqual(feed.sha(lf), feed.sha(crlf))

    def test_real_text_change_still_differs(self):
        a = self.write("a.cpp", b"int a;\r\n")
        b = self.write("b.cpp", b"int b;\r\n")
        self.assertNotEqual(feed.text_sha(a), feed.text_sha(b))

    def test_binary_is_hashed_as_it_is(self):
        binary = self.write("t.dbf", b"\x03\0\r\n\x1a")
        self.assertEqual(feed.text_sha(binary), feed.sha(binary))

    def test_strict_producer_check_accepts_a_crlf_checkout(self):
        repo = self.base / "repo"
        recorded = {}
        for name in feed.PRODUCERS:
            self.write("repo/" + name, b"line one\nline two\n")
            recorded[name] = feed.text_sha(repo / name)
            self.write("repo/" + name, b"line one\r\nline two\r\n")
        for name, digest in recorded.items():
            self.assertEqual(feed.text_sha(repo / name), digest, name)
        changed = feed.PRODUCERS[0]
        self.write("repo/" + changed, b"line one\r\nline 2\r\n")
        self.assertNotEqual(feed.text_sha(repo / changed), recorded[changed])

    def test_committed_feed_verifies_strictly_from_a_crlf_checkout(self):
        """End to end: the feed this tree points at, with every producer
        re-written CRLF, still verifies FULLY_VERIFIED; a real edit fails."""
        pointer = json.loads((ROOT / "labtalk/registries/current_ddict_feed.json").read_text(encoding="utf-8"))
        workspace = ROOT / pointer["workspace"]
        manifest = json.loads((workspace / "DDICT_MANIFEST.json").read_text(encoding="utf-8"))
        repo = self.base / "repo"
        shutil.copytree(workspace, repo / pointer["workspace"])
        shutil.copytree(ROOT / manifest["catalog"], repo / manifest["catalog"])
        for name in feed.PRODUCERS:
            data = (ROOT / name).read_bytes().replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
            self.write("repo/" + name, data)
        result = feed.verify_committed(repo / pointer["workspace"], repo, strict=True)
        self.assertEqual("FULLY_VERIFIED", result["source_state"])
        target = repo / feed.PRODUCERS[1]
        target.write_bytes(target.read_bytes() + b"// edited\r\n")
        with self.assertRaisesRegex(ValueError, "Stale producer"):
            feed.verify_committed(repo / pointer["workspace"], repo, strict=True)


if __name__ == "__main__":
    unittest.main()
