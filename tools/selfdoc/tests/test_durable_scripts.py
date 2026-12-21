# @dottalk.file v1
# subsystem: selfdoc
# layer: test
# owns: unit tests for tools/selfdoc/durable_scripts.py (the durable-script signals)
# project: project.x64base.runtime
# lane: AIF-181
# owner: member.derald
# status: candidate
# entry: python -m unittest tools.selfdoc.tests.test_durable_scripts
from __future__ import annotations

import importlib.util
import subprocess
import tempfile
import unittest
from pathlib import Path


SCRIPT = Path(__file__).resolve().parents[1] / "durable_scripts.py"
SPEC = importlib.util.spec_from_file_location("durable_scripts", SCRIPT)
MOD = importlib.util.module_from_spec(SPEC)
assert SPEC.loader
SPEC.loader.exec_module(MOD)

FILES = {
    "tools/staging/prepush_gate.py": "run('tools/a/gated.py')\n",
    "tools/a/gated.py": "print(1)\n",
    "tools/b/cited.py": "print(2)\n",
    "tools/b/lonely.py": "print(3)\n",
    "tools/c/tasked.ps1": "Write-Host hi\n",
    "tools/d/register.ps1": "Register-ScheduledTask -Action tools/c/tasked.ps1\n",
    "dup/one/run.ps1": "x\n",
    "dup/two/run.ps1": "y\n",
    "CLAUDE.md": "Use dup run.ps1 here, and tools/b/lonely.py is not named elsewhere.\n",
    "docs/x1.md": "see cited.py\n",
    "docs/x2.md": "see tools/b/cited.py\n",
    "docs/sub/x3.md": "cited.py run.ps1\n",
    "tools/b/sibling.md": "cited.py (same folder, does not count)\n",
}


class DurableRuleTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.tmp = tempfile.TemporaryDirectory()
        root = Path(cls.tmp.name)
        for rel, text in FILES.items():
            p = root / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(text, encoding="utf-8")
        subprocess.run(["git", "init", "-q", str(root)], check=True)
        subprocess.run(["git", "-C", str(root), "add", "-A"], check=True)
        res = MOD.measure(root)
        cls.rows = {r["path"]: r for r in res["rows"]}

    @classmethod
    def tearDownClass(cls) -> None:
        cls.tmp.cleanup()

    def test_gate_signal(self) -> None:
        self.assertIn("gate", self.rows["tools/a/gated.py"]["signals"])

    def test_task_signal(self) -> None:
        self.assertIn("task", self.rows["tools/c/tasked.ps1"]["signals"])

    def test_doc_signal_by_path(self) -> None:
        self.assertIn("doc", self.rows["tools/b/lonely.py"]["signals"])

    def test_cited_needs_three_files_outside_its_folder(self) -> None:
        row = self.rows["tools/b/cited.py"]
        self.assertEqual(row["cited_by"], 3)
        self.assertIn("cited", row["signals"])

    def test_ambiguous_base_name_is_not_counted(self) -> None:
        for rel in ("dup/one/run.ps1", "dup/two/run.ps1"):
            self.assertFalse(self.rows[rel]["durable"], rel)

    def test_the_gate_file_itself_is_durable_only_by_its_own_signals(self) -> None:
        self.assertNotIn("gate", self.rows["tools/staging/prepush_gate.py"]["signals"])


if __name__ == "__main__":
    unittest.main()
