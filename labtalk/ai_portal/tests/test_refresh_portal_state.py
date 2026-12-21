# @dottalk.file v1
# subsystem: ai_portal
# layer: test
# owns: unit tests for refresh_portal_state.py
# project: project.x64base.runtime
# lane: AIF-136
# owner: member.derald
# status: candidate
# entry: python -m unittest labtalk/ai_portal/tests/test_refresh_portal_state.py
# invoked_by: manual
from __future__ import annotations

import contextlib
import io
import sys
import unittest
from pathlib import Path
from unittest import mock


LABTALK_ROOT = Path(__file__).resolve().parents[2]
if str(LABTALK_ROOT) not in sys.path:
    sys.path.insert(0, str(LABTALK_ROOT))

from ai_portal import refresh_portal_state


class RefreshPortalStateTests(unittest.TestCase):
    def test_default_scope_excludes_physical_storage_walk(self) -> None:
        labels = [step.label for step in refresh_portal_state.selected_steps(False)]
        self.assertNotIn("memory inventory", labels)
        self.assertNotIn("memory classification", labels)
        self.assertIn("seed budget", labels)
        self.assertIn("mandatory tracked onboarding", labels)
        self.assertIn("identifier status", labels)
        self.assertIn("Portal readiness", labels)
        self.assertIn("Portal truth audit report", labels)
        self.assertIn("recall graph tracked targets", labels)

    def test_read_only_scope_never_materializes_the_audit_report(self) -> None:
        steps = refresh_portal_state.selected_steps(False, check=True)
        self.assertNotIn("Portal truth audit report", [step.label for step in steps])
        gate = next(step for step in steps if step.label == "Portal readiness")
        self.assertEqual(gate.check_args, ("--audit-check",))

    def test_optional_bbs_outage_cannot_fail_readiness(self) -> None:
        steps = (refresh_portal_state.RefreshStep("green", "green.py"),)
        stdout = io.StringIO()
        with (
            mock.patch.object(refresh_portal_state, "selected_steps", return_value=steps),
            mock.patch.object(refresh_portal_state, "run_step", return_value=True),
            mock.patch.object(refresh_portal_state.socket, "create_connection", side_effect=OSError),
            contextlib.redirect_stdout(stdout),
        ):
            result = refresh_portal_state.main(["--check"])
        self.assertEqual(result, 0)
        self.assertIn("OPTIONAL  BBS", stdout.getvalue())
        self.assertIn("unavailable", stdout.getvalue())

    def test_f0_policy_gates_follow_tier0_generation(self) -> None:
        labels = [step.label for step in refresh_portal_state.STEPS]
        self.assertEqual(
            labels[:3],
            ["tier-0 state", "seed budget", "mandatory tracked onboarding"],
        )

    def test_f0_policy_gates_reuse_their_authoritative_tools(self) -> None:
        by_label = {step.label: step for step in refresh_portal_state.STEPS}
        self.assertEqual(
            by_label["seed budget"].relative_script,
            "tools/staging/check_seed_budget.py",
        )
        self.assertEqual(
            by_label["mandatory tracked onboarding"].relative_script,
            "labtalk/ai_portal/check_mandatory_tracked.py",
        )

    def test_storage_scope_preserves_inventory_before_classification(self) -> None:
        labels = [step.label for step in refresh_portal_state.selected_steps(True)]
        self.assertLess(labels.index("history summary"), labels.index("memory inventory"))
        self.assertLess(labels.index("memory inventory"), labels.index("memory classification"))
        self.assertLess(labels.index("memory classification"), labels.index("memory pilot manifest"))

    def test_deterministic_generators_use_check_mode(self) -> None:
        by_label = {step.label: step for step in refresh_portal_state.STEPS}
        self.assertEqual(by_label["tier-0 state"].check_args, ("--check",))
        self.assertEqual(by_label["identifier status"].check_args, ("--check",))
        self.assertEqual(by_label["feed status"].check_args, ("--check",))
        self.assertEqual(by_label["history summary"].check_args, ("--check",))

    def test_failure_output_is_bounded(self) -> None:
        rendered = refresh_portal_state.clipped("a" * 5000, limit=100)
        self.assertLess(len(rendered), 140)
        self.assertIn("output clipped", rendered)

    def test_current_tier0_keeps_clone_visibility_in_refresh_summary(self) -> None:
        step = next(step for step in refresh_portal_state.STEPS if step.label == "tier-0 state")
        stdout = io.StringIO()
        result = mock.Mock(
            returncode=0,
            stdout="tier0: current -- working-copy snapshot\n"
                   "tier0: fresh clone (cached upstream origin/development) -- different from working copy\n",
        )
        with (
            mock.patch.object(refresh_portal_state.subprocess, "run", return_value=result),
            contextlib.redirect_stdout(stdout),
        ):
            self.assertTrue(refresh_portal_state.run_step(step, check=True))
        self.assertIn("PASS  tier-0 state -- tier0: current -- working-copy snapshot", stdout.getvalue())
        self.assertIn("fresh clone (cached upstream origin/development) -- different", stdout.getvalue())

    def test_check_summary_counts_successes_not_attempts(self) -> None:
        steps = (
            refresh_portal_state.RefreshStep("green", "green.py"),
            refresh_portal_state.RefreshStep("red", "red.py"),
        )
        stdout = io.StringIO()
        stderr = io.StringIO()
        with (
            mock.patch.object(refresh_portal_state, "selected_steps", return_value=steps),
            mock.patch.object(refresh_portal_state, "run_step", side_effect=(True, False)),
            contextlib.redirect_stdout(stdout),
            contextlib.redirect_stderr(stderr),
        ):
            result = refresh_portal_state.main(["--check"])

        self.assertEqual(result, 1)
        self.assertIn("portal-state: check (control plane)", stdout.getvalue())
        self.assertIn("1/2 step(s) passed; failed: red", stderr.getvalue())

    def test_success_summary_reports_all_steps_passed(self) -> None:
        steps = (refresh_portal_state.RefreshStep("green", "green.py"),)
        stdout = io.StringIO()
        with (
            mock.patch.object(refresh_portal_state, "selected_steps", return_value=steps),
            mock.patch.object(refresh_portal_state, "run_step", return_value=True),
            contextlib.redirect_stdout(stdout),
        ):
            result = refresh_portal_state.main([])

        self.assertEqual(result, 0)
        self.assertIn("portal-state: PASS -- 1/1 step(s) passed", stdout.getvalue())


if __name__ == "__main__":
    unittest.main()
