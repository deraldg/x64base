---
name: mdo
description: Where the Master Document Organizer (MDO, the manualgen engine) lives in the x64base / DotTalk++ tree -- how the developer manual is harvested, assembled, reviewed and promoted, and which of its many artifacts is current. Use when working in docs/manuals/developer/manualgen, tools/manualgen, MDO-/PIP- status files, work orders or review packets, or the MAN catalog. For provenance and validation, use the selfdoc skill; for a full documentation push, start from the full-stack recall trigger.
---

# MDO -- the manual assembly and promotion layer, by pointer


    budget      : 16384 B hard ceiling, matching the Tier 1 seed and the x64base
                  skill. When it binds, SPLIT into reference files beside this one
                  rather than cut. Enforced by `tools/staging/check_seed_budget.py`.

Does not restate `CLAUDE.md` or the Tier 1 seed. No counts here; measure them.

**Purpose, in one line.** MDO (manualgen) assembles reviewed evidence into
manuals and promotes them through gated packets; it publishes views, it is not
an authority.

    SelfDoc preserves evidence. The manuals teach and explain evidence.
                                  -- docs/governance/02_selfdoc_and_mdo_roles.md

## Which artifact is current

The manualgen folder holds hundreds of numbered status files. **Do not infer
"current" from the highest MDO number or the newest file.** Read the pointers:

| You want | Go to |
| --- | --- |
| The manual a human should read first | `docs/manuals/developer/manualgen/accepted_artifacts/ACTIVE_PRIMARY_READER_ARTIFACT.txt` (names the file) |
| The accepted canonical manifest | `docs/manuals/developer/manualgen/accepted_manifests/ACTIVE_MANUALGEN_MANIFEST.txt` |
| What each publication lane is for | `docs/manuals/developer/manualgen/published/README.md` -- several lanes, only one primary reader (NOT tracked as of 2026-11-30, OI-011) |
| Reading order and lane policy | `docs/manuals/developer/README.md` (names the current milestone packets) |
| The current milestone | the `MDO-*E_*_PACKET.md` that README names, under `manualgen/review_packets/` |

## Where things live

| You want | Go to |
| --- | --- |
| The engine and its commands | `tools/manualgen/manualgen.py` + `manualgen_lib/`; command list in `tools/manualgen/README.md` |
| Drift checks (report-only) | `tools/manualgen/check_manual_drift.py`, `check_contract_status_drift.py`, `check_harvest_ascii.py` |
| Assembly | `tools/manualgen/assemble_manual.py`, `manual_assembly_manifest.yaml`; workspace rule `docs/maintenance/lanes/full_stack_documentation/MANUALGEN_ASSEMBLY_WORKSPACE_SELECTION_CONTRACT_V1.md` (NOT tracked as of 2026-11-30) |
| Stage contracts (harvest, curation, disposition, section delta, selective merge, prose review) | `docs/maintenance/lanes/full_stack_documentation/MANUALGEN_*_CONTRACT_V1.md` and dated `*_DECISION_*.md` |
| HELP/META harvest | `docs/manuals/developer/manualgen/harvested/`; input contract `MANUALGEN_HELP_META_HARVEST_INPUT_CONTRACT_V1.md` |
| The MAN catalog (DBF) | `docs/manuals/developer/manualgen/accepted_catalogs/` (`man_catalog_v1`, `manstar_native_reference_v1`); `manualgen.py ... manual catalog status` |
| Work orders, review packets, status | `manualgen/work_orders/`, `manualgen/review_packets/`, `MDO-*_STATUS.md`, `PIP-*_STATUS.md` (prose pipeline) |
| Reports | `manualgen/reports/mdo_*`, catalog evidence under `accepted_catalogs/*/evidence/reports/` |
| Dataflow | `labtalk/diagrams/mdo_manualgen_publication_dataflow_v0.mmd`, `mdo_guarded_help_cmdhelpchk_dataflow_v0.mmd` |
| Origin lanes | AIF-035 (manual assembly), AIF-068 (harvest feeder) in `docs/ai-friendly/AI_INTERACTION_INTAKE_QUEUE_V1.md` |

## Traps

- **Use `.venv312`, not the vcpkg Python.** Older MDO packets and run records
  still name the vcpkg interpreter, which has no PyYAML (the README was
  corrected 2026-11-30). If a manualgen command fails on a missing module,
  report the interpreter you used before calling it a defect.

        cd (git rev-parse --show-toplevel)
        $py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
        & $py12 .\tools\manualgen\manualgen.py version

- **Most commands are candidate or report builders.** Anything named `apply-*`
  writes the canonical manual and needs an authorization record (`--authorization-record`).
  Do not run an apply step without the owner's go-ahead.
- **A draft bundle being newer than the primary reader is normal.** Drafts are
  not promoted automatically (`docs/manuals/developer/README.md`, lane policy).
- **The manual is a view.** A claim in it is checked against source, runtime or
  CMDHELPCHK, never the reverse. Use the x64base skill for which table is
  authoritative.
- **A full documentation push is a separate, governed run.** Start from
  `python labtalk/ai_portal/recall.py fullstack_doc_push` and
  `docs/maintenance/lanes/full_stack_documentation/README.md`; manualgen is one
  phase inside it.
