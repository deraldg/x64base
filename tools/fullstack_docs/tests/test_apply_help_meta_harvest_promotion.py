from __future__ import annotations

import importlib.util
import json
import tempfile
import unittest
from pathlib import Path
from unittest import mock


HERE = Path(__file__).resolve().parents[1]


def load_module(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    assert spec.loader
    spec.loader.exec_module(module)
    return module


PLANNER = load_module(
    "harvest_promotion_planner_for_apply_test",
    HERE / "build_help_meta_harvest_promotion_plan.py",
)
APPLY = load_module(
    "harvest_promotion_apply",
    HERE / "apply_help_meta_harvest_promotion.py",
)

TEST_PACKAGE_FILES = tuple(PLANNER.REQUIRED_FILES) + (PLANNER.MANIFEST_NAMES[0],)


class HarvestPromotionApplyTests(unittest.TestCase):
    def fixture(self, root: Path):
        candidate = root / "candidate"
        canonical = root / "canonical"
        package = root / "package"
        candidate.mkdir()
        canonical.mkdir()
        for index, name in enumerate(TEST_PACKAGE_FILES):
            before = f"before-{index}\n"
            after = before if index % 2 else f"after-{index}\n"
            (canonical / name).write_bytes(before.encode())
            (candidate / name).write_bytes(after.encode())
        with mock.patch.object(PLANNER, "audit_workspace") as audit:
            audit.side_effect = [{"status": "PASS"}, {"status": "FAIL"}]
            plan = PLANNER.build_plan(
                root,
                candidate,
                canonical,
                package,
                "DOCFLUSH-TEST-APPLY",
                "2026-08-26T00:00:00Z",
            )
        plan_path = package / "help_meta_harvest_promotion_plan.json"
        authorization = package / "AUTHORIZATION.md"
        authorization.write_text(
            "\n".join([
                "Decision: authorized for canonical harvest apply.",
                f"Plan run: `{plan['run_id']}`.",
                f"Plan manifest SHA-256: `{APPLY.sha256(plan_path)}`.",
                f"Mutation ledger SHA-256: `{plan['mutation_ledger_sha256']}`.",
                f"Mutation rows authorized: {plan['planned_mutation_rows']}.",
            ]),
            encoding="utf-8",
        )
        return candidate, canonical, package, plan, plan_path, authorization

    def write_envelope(
        self,
        path: Path,
        plan: dict[str, object],
        plan_path: Path,
        **overrides: object,
    ) -> Path:
        envelope: dict[str, object] = {
            "schema": "dottalk.fullstack.authorization_envelope.v1",
            "authorization_id": "AUTH-DOCFLUSH-TEST-APPLY-001",
            "lane": "AIF-171",
            "run_id": plan["run_id"],
            "mode": "APPLY",
            "operation": "canonical_help_meta_harvest_promotion",
            "binding": {
                "plan_sha256": APPLY.sha256(plan_path),
                "ledger_sha256": plan["mutation_ledger_sha256"],
            },
            "targets": {
                "selector": "BOUND_LEDGER_ROWS",
                "count": plan["planned_mutation_rows"],
            },
            "completion": sorted(APPLY.ENVELOPE_REQUIRED_COMPLETION),
            "stop_state": "M4_APPLIED_E5_GREEN",
            "continuation": {
                "automatic": ["ROLLBACK_ON_FAILURE"],
                "eligible_next": ["M5_REMEASURE"],
                "new_envelope": ["MANUAL_ACCEPTANCE"],
            },
            "owner_authorization": {
                "status": "GRANTED",
                "source": "DIRECT_USER_MESSAGE",
            },
        }
        envelope.update(overrides)
        path.write_text(json.dumps(envelope, indent=2) + "\n", encoding="utf-8")
        return path

    @mock.patch.object(APPLY, "audit_workspace")
    def test_authorized_apply_backs_up_and_replaces_exact_rows(self, audit) -> None:
        audit.side_effect = [{"status": "PASS"}, {"status": "PASS"}]
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            candidate, canonical, package, plan, plan_path, authorization = self.fixture(root)
            record = APPLY.apply_plan(
                root,
                plan_path,
                authorization,
                root / "backup",
                package / "execution.json",
                plan["run_id"],
                "2026-08-26T01:00:00Z",
            )
            self.assertEqual("APPLIED", record["status"])
            self.assertEqual(plan["planned_mutation_rows"], record["canonical_files_mutated"])
            for row in record["rows"]:
                self.assertEqual(row["after_sha256"], APPLY.sha256(root / row["target"]))
                self.assertEqual(row["before_sha256"], APPLY.sha256(root / row["backup"]))

    @mock.patch.object(APPLY, "audit_workspace")
    def test_missing_authorization_fails_before_mutation(self, audit) -> None:
        audit.return_value = {"status": "PASS"}
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            _candidate, canonical, package, plan, plan_path, authorization = self.fixture(root)
            authorization.write_text("not authorized\n", encoding="utf-8")
            before = {path.name: path.read_bytes() for path in canonical.iterdir()}
            record = APPLY.apply_plan(
                root,
                plan_path,
                authorization,
                root / "backup",
                package / "execution.json",
                plan["run_id"],
                "2026-08-26T01:00:00Z",
            )
            after = {path.name: path.read_bytes() for path in canonical.iterdir()}
            self.assertEqual("FAIL_PREFLIGHT", record["status"])
            self.assertEqual(before, after)

    @mock.patch.object(APPLY, "audit_workspace")
    def test_hash_bound_envelope_applies_and_is_recorded(self, audit) -> None:
        audit.side_effect = [{"status": "PASS"}, {"status": "PASS"}]
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            _candidate, _canonical, package, plan, plan_path, _authorization = self.fixture(root)
            envelope = self.write_envelope(package / "authorization.json", plan, plan_path)
            record = APPLY.apply_plan(
                root,
                plan_path,
                None,
                root / "backup",
                package / "execution.json",
                plan["run_id"],
                "2026-08-26T01:00:00Z",
                authorization_envelope_path=envelope,
            )
            self.assertEqual("APPLIED", record["status"])
            self.assertEqual("envelope_v1", record["authorization_format"])
            self.assertEqual(APPLY.sha256(envelope), record["authorization_sha256"])

    @mock.patch.object(APPLY, "audit_workspace")
    def test_envelope_binding_mismatch_fails_before_mutation(self, audit) -> None:
        audit.return_value = {"status": "PASS"}
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            _candidate, canonical, package, plan, plan_path, _authorization = self.fixture(root)
            envelope = self.write_envelope(
                package / "authorization.json",
                plan,
                plan_path,
                binding={
                    "plan_sha256": "0" * 64,
                    "ledger_sha256": plan["mutation_ledger_sha256"],
                },
            )
            before = {path.name: path.read_bytes() for path in canonical.iterdir()}
            record = APPLY.apply_plan(
                root,
                plan_path,
                None,
                root / "backup",
                package / "execution.json",
                plan["run_id"],
                "2026-08-26T01:00:00Z",
                authorization_envelope_path=envelope,
            )
            after = {path.name: path.read_bytes() for path in canonical.iterdir()}
            self.assertEqual("FAIL_PREFLIGHT", record["status"])
            self.assertIn(
                "AUTHORIZATION_ENVELOPE_PLAN_HASH_MISMATCH",
                record["findings"],
            )
            self.assertEqual(before, after)

    @mock.patch.object(APPLY, "audit_workspace")
    def test_envelope_missing_apply_control_fails_before_mutation(self, audit) -> None:
        audit.return_value = {"status": "PASS"}
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            _candidate, canonical, package, plan, plan_path, _authorization = self.fixture(root)
            incomplete = sorted(
                APPLY.ENVELOPE_REQUIRED_COMPLETION - {"COMPLETE_BACKUP"}
            )
            envelope = self.write_envelope(
                package / "authorization.json",
                plan,
                plan_path,
                completion=incomplete,
            )
            before = {path.name: path.read_bytes() for path in canonical.iterdir()}
            record = APPLY.apply_plan(
                root,
                plan_path,
                None,
                root / "backup",
                package / "execution.json",
                plan["run_id"],
                "2026-08-26T01:00:00Z",
                authorization_envelope_path=envelope,
            )
            after = {path.name: path.read_bytes() for path in canonical.iterdir()}
            self.assertEqual("FAIL_PREFLIGHT", record["status"])
            self.assertIn(
                "AUTHORIZATION_ENVELOPE_COMPLETION_MISSING:COMPLETE_BACKUP",
                record["findings"],
            )
            self.assertEqual(before, after)

    def test_envelope_operation_bindings_fail_closed(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            _candidate, _canonical, package, plan, plan_path, _authorization = self.fixture(root)
            base_path = self.write_envelope(
                package / "authorization.json", plan, plan_path
            )
            base = json.loads(base_path.read_text(encoding="utf-8"))
            cases = (
                ("mode", "PLAN", "AUTHORIZATION_ENVELOPE_MODE:APPLY"),
                (
                    "operation",
                    "manual_acceptance",
                    "AUTHORIZATION_ENVELOPE_OPERATION:canonical_help_meta_harvest_promotion",
                ),
                ("run_id", "OTHER-RUN", "AUTHORIZATION_ENVELOPE_RUN_MISMATCH"),
            )
            for field, value, expected in cases:
                with self.subTest(field=field):
                    envelope = dict(base)
                    envelope[field] = value
                    findings = APPLY.authorization_envelope_findings(
                        envelope, plan, APPLY.sha256(plan_path)
                    )
                    self.assertIn(expected, findings)

            target_cases = (
                (
                    {"selector": "NAMED_PATHS", "count": plan["planned_mutation_rows"]},
                    "AUTHORIZATION_ENVELOPE_TARGET_SELECTOR_MISMATCH",
                ),
                (
                    {"selector": "BOUND_LEDGER_ROWS", "count": 999},
                    "AUTHORIZATION_ENVELOPE_TARGET_COUNT_MISMATCH",
                ),
            )
            for targets, expected in target_cases:
                with self.subTest(targets=targets):
                    envelope = dict(base)
                    envelope["targets"] = targets
                    findings = APPLY.authorization_envelope_findings(
                        envelope, plan, APPLY.sha256(plan_path)
                    )
                    self.assertIn(expected, findings)

            envelope = dict(base)
            envelope["continuation"] = {
                "automatic": [],
                "eligible_next": [],
                "new_envelope": [],
            }
            findings = APPLY.authorization_envelope_findings(
                envelope, plan, APPLY.sha256(plan_path)
            )
            self.assertIn(
                "AUTHORIZATION_ENVELOPE_AUTOMATIC_MISSING:ROLLBACK_ON_FAILURE",
                findings,
            )

    @mock.patch.object(APPLY, "audit_workspace")
    def test_mid_apply_failure_restores_every_before_hash(self, audit) -> None:
        audit.return_value = {"status": "PASS"}
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            _candidate, canonical, package, plan, plan_path, authorization = self.fixture(root)
            before = {path.name: path.read_bytes() for path in canonical.iterdir()}
            calls = {"apply": 0, "failed": False}

            def fail_once(path: Path, value: bytes, token: str) -> None:
                if "rollback" not in token:
                    calls["apply"] += 1
                    if calls["apply"] == 2 and not calls["failed"]:
                        calls["failed"] = True
                        raise RuntimeError("injected write failure")
                APPLY.atomic_write(path, value, token)

            record = APPLY.apply_plan(
                root,
                plan_path,
                authorization,
                root / "backup",
                package / "execution.json",
                plan["run_id"],
                "2026-08-26T01:00:00Z",
                writer=fail_once,
            )
            after = {path.name: path.read_bytes() for path in canonical.iterdir()}
            self.assertEqual("FAILED_ROLLED_BACK", record["status"])
            self.assertEqual(1, record["rollback_performed"])
            self.assertEqual(before, after)

    @mock.patch.object(APPLY, "audit_workspace")
    def test_manual_rollback_is_after_hash_guarded(self, audit) -> None:
        audit.side_effect = [{"status": "PASS"}, {"status": "PASS"}]
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            _candidate, canonical, package, plan, plan_path, authorization = self.fixture(root)
            before = {path.name: path.read_bytes() for path in canonical.iterdir()}
            execution_record = package / "execution.json"
            applied = APPLY.apply_plan(
                root,
                plan_path,
                authorization,
                root / "backup",
                execution_record,
                plan["run_id"],
                "2026-08-26T01:00:00Z",
            )
            self.assertEqual("APPLIED", applied["status"])
            rolled_back = APPLY.rollback_execution(
                root,
                execution_record,
                plan["run_id"],
                "2026-08-26T02:00:00Z",
                package / "rollback.json",
            )
            after = {path.name: path.read_bytes() for path in canonical.iterdir()}
            self.assertEqual("ROLLED_BACK", rolled_back["status"])
            self.assertEqual(before, after)


if __name__ == "__main__":
    unittest.main()
