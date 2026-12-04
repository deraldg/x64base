---
ai_report_audit:
  schema: ai-report-audit-v1
  report_id: AIPR-20261203-053
  recorded_at_utc: 2026-12-04T02:05:33Z
  run_id: CODEX-20261203-ODBC-010
  authored_by: member.ai.codex
  planned_by: member.derald
  agent:
    provider: OpenAI
    product: Codex
    model: not_exposed
    access_mode: local_write
  session:
    id: CODEX-20261203-ODBC-010
    chat_reference: not_exposed
  project:
    id: project.x64base.odbc
    root: D:/code/ccode
  git:
    branch: development
    baseline_commit: f9789f30a587c0c4b7188fa415f8b2c9a41a8b31
  authorization:
    requested_by: maintainer
    scope: Finish ODBC-010 without catalogs, inspect, keep SQLSEL and CTest green, commit owned code and report locally; no push
  report:
    path: docs/maintenance/SESSION_CLOSEOUT_ODBC010_2026-12-03.md
    kind: session_closeout
---

# ODBC-010 text and lossless double conversions

Date/logical character reads now use yyyy-mm-dd and 1/0. Binary double fields
are read losslessly from their native little-endian bytes. A caller-owned
SelectContext field decoder handles projection, predicates and JOIN input;
CLI contexts omit it. The existing ten-decimal native renderer is unchanged.
A Driver Manager test checks a >10dp value exactly through SELECT and JOIN.

Inspection reports ODBC_INSPECTION_20261203-175911 and
ODBC_INSPECTION_20261203-180023 under tools/odbc_inspect/reports capture the
three GAP-CLOSED probes and their promotion to regression guards. Final gate:
37 PASS, 6 KNOWN-GAP, 0 FAIL, 0 SKIP; ODBC CTest 3/3. Rebuilt CLI exact SQLSEL
18/18 and full CTest 45/45 are in labtalk/proofs/runs/20261203_aif177_odbc010/.
The shared tree gained identity_catalog_gate_smoke during this step; its
executable was built without source edits. A full CTest attempt saw an
intermittent lock sidecar cleanup failure; isolated retry and the subsequent
full run passed. Evidence retained; cause not established or claimed fixed.

Contract: X64BASE_ODBC_SPIKE_CONTRACT_V1 conversion preflight; handoff 12.3
owner split. No catalogs, parameter binding, DML or generated HELP changes.
Next Codex step is D7 memo decode and real memo fixtures. Claude owns catalogs.

WHAT_CHANGED: ODBC conversion code/tests, optional SQLsel field decoder, probes.
WHOSE_AREA: AIF-177 Codex; shared SQLsel API with CLI behavior preserved.
AUTHORIZATION: owner's ordered conversion and memo assignment; local commits only.
VERIFY: inspection -Label ODBC-010; captured SQLSEL 18/18 and full CTest 45/45.
UNDO: revert this scoped commit, preserving concurrent work.
RESIDUE: ignored inspection/build fixtures; no identity or BBS source edits.
No push. No full ODBC conformance or heterogeneous-client certification claim.
