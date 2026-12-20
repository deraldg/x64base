# @dottalk.file v1
# subsystem: docs
# layer: test
# owns: authorization envelope acceptance and refusal regression tests
# project: project.x64base.runtime
# lane: AIF-171
# owner: member.derald
# status: candidate
# entry: python -m unittest discover -s tools/fullstack_docs/tests -p test_validate_authorization_envelope.py
# invoked_by: unittest discovery
import copy
import importlib.util
import json
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[3]
TOOL = ROOT / "tools" / "fullstack_docs" / "validate_authorization_envelope.py"
SPEC = importlib.util.spec_from_file_location("validate_authorization_envelope", TOOL)
MODULE = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(MODULE)


def sample():
    return {
        "schema": "dottalk.fullstack.authorization_envelope.v1",
        "authorization_id": "AUTH-DOCFLUSH-20261013-001-M4-001",
        "lane": "AIF-171",
        "run_id": "DOCFLUSH-20261013-001-PHASE8-M4-001",
        "mode": "APPLY",
        "operation": "canonical_help_meta_harvest_promotion",
        "binding": {
            "plan_sha256": "0" * 64,
            "ledger_sha256": "A" * 64,
        },
        "targets": {"selector": "BOUND_LEDGER_ROWS", "count": 7},
        "completion": [
            "PRESTATE_RECHECK",
            "COMPLETE_BACKUP",
            "FAIL_CLOSED_APPLY",
            "SEMANTIC_READBACK",
            "FRESHNESS_CHECK",
            "APPLY_RESULT",
            "MAINTAINED_STATE_REFRESH",
        ],
        "stop_state": "M4_APPLIED_E5_GREEN",
        "continuation": {
            "automatic": ["ROLLBACK_ON_FAILURE"],
            "eligible_next": ["M5_REMEASURE"],
            "new_envelope": ["WEBSITE_MUTATION"],
        },
        "owner_authorization": {
            "status": "GRANTED",
            "source": "DIRECT_USER_MESSAGE",
        },
    }


def test_valid_envelope_passes():
    assert MODULE.validate(sample()) == []


def test_mutation_requires_granted_owner_authorization():
    data = sample()
    data["owner_authorization"]["status"] = "PROPOSED"
    findings = MODULE.validate(data)
    assert "OWNER: mutating mode requires GRANTED" in findings


def test_rejects_old_negative_boilerplate_field():
    data = sample()
    data["do_not"] = ["website", "commit", "push"]
    findings = MODULE.validate(data)
    assert any(item.startswith("ORTHOGONALITY: do_not") for item in findings)


def test_rejects_unbound_or_lowercase_hash():
    data = sample()
    data["binding"]["plan_sha256"] = "abc"
    findings = MODULE.validate(data)
    assert "BINDING: plan_sha256 must be 64 uppercase hex" in findings


def test_malformed_list_members_return_findings_instead_of_crashing():
    data = sample()
    data["completion"].append({"not": "a token"})
    data["continuation"]["automatic"].append(["NOT_A_TOKEN"])
    findings = MODULE.validate(data)
    assert "COMPLETION: values must be UPPER_SNAKE_CASE" in findings
    assert "CONTINUATION: automatic values must be UPPER_SNAKE_CASE" in findings


def test_cli_reports_pass(tmp_path):
    path = tmp_path / "envelope.json"
    path.write_text(json.dumps(sample()), encoding="utf-8")
    result = subprocess.run(
        [sys.executable, str(TOOL), "--envelope", str(path)],
        cwd=ROOT,
        capture_output=True,
        text=True,
    )
    assert result.returncode == 0
    assert "authorization-envelope: PASS" in result.stdout
