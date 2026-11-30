---
name: selfdoc
description: Where SelfDoc lives in the x64base / DotTalk++ tree -- the provenance and verification layer between source/runtime and the manuals. Use when working with source contracts, HELP/META/CMDHELPCHK lineage, the selfdoc/ manifests and registries, tools/selfdoc validators, or the SelfDoc diagrams. For manual assembly and publication, use the mdo skill; for which table is authoritative and how to prove a mutation, use x64base.
---

# SelfDoc -- the provenance layer, by pointer


    budget      : 16384 B hard ceiling, matching the Tier 1 seed and the x64base
                  skill. When it binds, SPLIT into reference files beside this one
                  rather than cut. Enforced by `tools/staging/check_seed_budget.py`.

Does not restate `CLAUDE.md` or the Tier 1 seed. No counts here; measure them.

**Purpose, in one line.** SelfDoc preserves provenance and verifies evidence; it
is not the authority for what the engine does and it does not publish.

The doctrine every SelfDoc document repeats, and the one to hold onto:

    Runtime proves. Source defines. HELP explains. Metadata organizes.
    CMDHELPCHK validates. SelfDoc preserves provenance.
    Manuals and diagrams are promoted views, not authority.

## Start here

| You want | Go to |
| --- | --- |
| The workflow: which lane owns, reads and writes what | `docs/HELP_METADATA_SELFDOC_WORKFLOW_v1.md` |
| SelfDoc vs MDO, in two sentences | `docs/governance/02_selfdoc_and_mdo_roles.md` (on the maintainer disk, NOT tracked as of 2026-11-30 -- absent from a clone) |
| The pipeline as the developer manual teaches it | `docs/manuals/developer/dev/dev-15-selfdoc-pipeline.md` (DEV-15) |
| Inventory of SelfDoc tools and stages (descriptive only) | `selfdoc/tool_manifest.yaml`, `selfdoc/pipeline_manifest.yaml` (`*_candidate_v1_1.yaml` are candidates, not active) |
| Cross-domain registry of collectors, validators and protected mutators | `selfdoc/metadata_system_registry_v1.json`; contract `docs/maintenance/lanes/full_stack_documentation/METADATA_SYSTEM_REGISTRY_CONTRACT_V1.md` |
| Other SelfDoc registries | `selfdoc/reference_identity_authority_v1.json`, `source_contract_vocabulary_v1.json`, `*_lineage_v1.json` -- each names its contract inside the manifest |
| Policies (lifecycle, imperfection, external tools, web feedback) | `selfdoc/SELFDOC_*_POLICY_v0.md`; probe plan `selfdoc/SELFDOC_INVENTORY_PROBE_PLAN_v0.md` |
| Validators | `tools/selfdoc/validate_*.py`, `audit_contracts.py`, `build_engine_feature_crosswalk.py` (tests in `tools/selfdoc/tests/`) |
| Engine feature crosswalk output | `labtalk/reports/selfdoc/x64base_engine_feature_crosswalk_v1.*` |
| Source metadata collector | `metacollect` -- `docs/maintenance/lanes/full_stack_documentation/METACOLLECT_RUNBOOK_V1.md` (standalone exe, not a CLI command, no launcher) |
| Diagrams | `labtalk/diagrams/SELFDOC_MDO_DATAFLOW_MAP_v0.md` is the index; complete DFD pack `HELP_MESSAGE_SELFDOC_COMPLETE_DFD_v1.md` |
| The teaching lab | `labtalk/labs/self_documenting_systems/` (AIF-003) |
| Website publication of SelfDoc | `docs/contracts/WEBSITE_SELFDOC_PUBLICATION_CONTRACT_V1.md` (recall node exists) |
| Registry rows | `selfdoc` lane of `project.x64base.runtime` and `selfdoc_publication` of `project.x64base.website` in `labtalk/registries/projects.yaml`; `app.dottalkpp.selfdoc` in `apps.yaml` |

Run Python validators under the repo venv, per `CLAUDE.md`:

    cd (git rev-parse --show-toplevel)
    $py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
    & $py12 .\tools\selfdoc\validate_metadata_system_registry.py --json

## Traps

- **The manifests are descriptive, not executable.** Every one says
  `execution_authority: false` and `promotion_authority: false`. A stage listed
  there is a record that it was reviewed, not a command to run it.
- **SelfDoc is report-only until a review gate authorizes a mutation.** A
  validator that finds drift reports it; it does not license fixing HELP, META
  or a DBF. Mutations go through the guarded MDO/CMDHELPCHK apply packets.
- **A diagram or manual page is never the evidence.** Trace a claim back to
  source, a runtime capture or CMDHELPCHK before repeating it.
- **Many SelfDoc documents are `_v0` drafts.** Prefer the contract a manifest
  names over a `_v0` policy when they disagree, and say which one you used.
- **The full-stack doc push is the process that runs SelfDoc end to end.** For a
  push, start at `trigger.fullstack_doc_push` (`python labtalk/ai_portal/recall.py
  fullstack_doc_push`) and the lane README, not here.
