#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: docs
# layer: tool
# owns: validation of normalized full-stack authorization envelopes
# project: project.x64base.runtime
# lane: AIF-171
# owner: member.derald
# status: candidate
# entry: python tools/fullstack_docs/validate_authorization_envelope.py --help
# invoked_by: tools/fullstack_docs/apply_help_meta_harvest_promotion.py
"""Validate one normalized full-stack authorization envelope.

This validator checks the orthogonal process fields. It does not grant
authorization, inspect the bound plan, or execute any operation.
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path


SCHEMA = "dottalk.fullstack.authorization_envelope.v1"
MODES = {"MEASURE", "PLAN", "APPLY", "ROLLBACK", "DELIVER", "PUBLISH"}
MUTATING_MODES = {"APPLY", "ROLLBACK", "DELIVER", "PUBLISH"}
SHA256_RE = re.compile(r"^[0-9A-F]{64}$")
TOKEN_RE = re.compile(r"^[A-Z][A-Z0-9_]*$")
OPERATION_RE = re.compile(r"^[a-z][a-z0-9_]*$")


def _nonempty_string(value: object) -> bool:
    return isinstance(value, str) and bool(value.strip())


def validate(data: object) -> list[str]:
    findings: list[str] = []
    if not isinstance(data, dict):
        return ["ROOT: envelope must be a JSON object"]

    required = {
        "schema",
        "authorization_id",
        "lane",
        "run_id",
        "mode",
        "operation",
        "binding",
        "targets",
        "completion",
        "stop_state",
        "continuation",
        "owner_authorization",
    }
    missing = sorted(required - set(data))
    for field in missing:
        findings.append(f"MISSING: {field}")

    if data.get("schema") != SCHEMA:
        findings.append(f"SCHEMA: expected {SCHEMA}")
    if not _nonempty_string(data.get("authorization_id")):
        findings.append("IDENTITY: authorization_id must be nonempty")
    if not re.fullmatch(r"AIF-[0-9]+", str(data.get("lane", ""))):
        findings.append("IDENTITY: lane must match AIF-N")
    if not _nonempty_string(data.get("run_id")):
        findings.append("IDENTITY: run_id must be nonempty")

    mode = data.get("mode")
    if mode not in MODES:
        findings.append("MODE: unsupported mode")
    operation = data.get("operation")
    if not isinstance(operation, str) or not OPERATION_RE.fullmatch(operation):
        findings.append("OPERATION: use lower_snake_case")

    binding = data.get("binding")
    if not isinstance(binding, dict) or not binding:
        findings.append("BINDING: at least one named SHA-256 is required")
    else:
        for name, value in binding.items():
            if not name.endswith("_sha256"):
                findings.append(f"BINDING: {name} must end in _sha256")
            if not isinstance(value, str) or not SHA256_RE.fullmatch(value):
                findings.append(f"BINDING: {name} must be 64 uppercase hex")

    targets = data.get("targets")
    if not isinstance(targets, dict):
        findings.append("TARGETS: targets must be an object")
    else:
        selector = targets.get("selector")
        if selector not in {"BOUND_LEDGER_ROWS", "NAMED_PATHS", "BOUND_GRAPH_NODES"}:
            findings.append("TARGETS: unsupported selector")
        count = targets.get("count")
        if not isinstance(count, int) or isinstance(count, bool) or count < 1:
            findings.append("TARGETS: count must be a positive integer")

    completion = data.get("completion")
    if not isinstance(completion, list) or not completion:
        findings.append("COMPLETION: nonempty list required")
    else:
        valid_completion: list[str] = []
        for value in completion:
            if not isinstance(value, str) or not TOKEN_RE.fullmatch(value):
                findings.append("COMPLETION: values must be UPPER_SNAKE_CASE")
            else:
                valid_completion.append(value)
        if len(valid_completion) != len(set(valid_completion)):
            findings.append("COMPLETION: duplicate value")

    if not _nonempty_string(data.get("stop_state")):
        findings.append("STOP_STATE: stop_state must be nonempty")

    continuation = data.get("continuation")
    if not isinstance(continuation, dict):
        findings.append("CONTINUATION: continuation must be an object")
    else:
        allowed = {"automatic", "eligible_next", "new_envelope"}
        unknown = sorted(set(continuation) - allowed)
        for field in unknown:
            findings.append(f"CONTINUATION: unsupported field {field}")
        for field in allowed:
            values = continuation.get(field, [])
            if not isinstance(values, list):
                findings.append(f"CONTINUATION: {field} must be a list")
                continue
            valid_values: list[str] = []
            for value in values:
                if not isinstance(value, str) or not TOKEN_RE.fullmatch(value):
                    findings.append(
                        f"CONTINUATION: {field} values must be UPPER_SNAKE_CASE"
                    )
                else:
                    valid_values.append(value)
            if len(valid_values) != len(set(valid_values)):
                findings.append(f"CONTINUATION: duplicate in {field}")

    owner = data.get("owner_authorization")
    if not isinstance(owner, dict):
        findings.append("OWNER: owner_authorization must be an object")
    else:
        status = owner.get("status")
        source = owner.get("source")
        if status not in {"PROPOSED", "GRANTED", "REVOKED"}:
            findings.append("OWNER: unsupported status")
        if not _nonempty_string(source):
            findings.append("OWNER: source must be nonempty")
        if mode in MUTATING_MODES and status != "GRANTED":
            findings.append("OWNER: mutating mode requires GRANTED")

    # The old anti-pattern is intentionally not part of the schema.
    for field in ("do_not", "not_authorized", "forbidden_operations"):
        if field in data:
            findings.append(
                f"ORTHOGONALITY: {field} is boilerplate; use continuation.new_envelope"
            )

    return findings


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Validate one full-stack authorization envelope without executing it."
    )
    parser.add_argument("--envelope", required=True, type=Path)
    args = parser.parse_args()

    try:
        data = json.loads(args.envelope.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        print(f"authorization-envelope: FAIL -- {exc}")
        return 2

    findings = validate(data)
    if findings:
        print(f"authorization-envelope: FAIL -- {len(findings)} finding(s)")
        for finding in findings:
            print(f"  - {finding}")
        return 1

    print(
        "authorization-envelope: PASS -- "
        f"{data['mode']} {data['operation']} targets={data['targets']['count']} "
        f"stop={data['stop_state']}"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())

