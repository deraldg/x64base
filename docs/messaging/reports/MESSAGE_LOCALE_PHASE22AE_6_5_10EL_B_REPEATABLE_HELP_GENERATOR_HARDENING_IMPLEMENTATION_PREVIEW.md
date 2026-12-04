# EL-B Repeatable HELP Generator Hardening Implementation Preview

Status: `MESSAGE_CATALOG_PHASE22AE_6_5_10EL_B_REPEATABLE_HELP_GENERATOR_HARDENING_IMPLEMENTATION_PREVIEW_REPORT_ONLY_GREEN_CROSS_PLATFORM_PYTHON_CPP_PLAN_CAPTURED_IMPLEMENTATION_HELD`

## Scope

EL-B is report-only. It previews the cross-platform Python 3.12 and C++/DotTalk++ implementation work needed to make generated HELP/message maintenance repeatable and supportable. It does not implement source changes.

## Preconditions

- EK-B green status found: 1
- EK-B savepoint present: 1

## Boundary

- implementation executed by el b: 0
- active help dbf write by el b: 0
- help data apply by el b: 0
- cmdhelpchk apply by el b: 0
- source mutation by el b: 0
- latest pointer changed by el b: 0
- active cdx lmdb rebuild by el b: 0

## Implementation Preview Rows

| Row | Component | Scope | Preview | Future Gate |
|---|---|---|---|---|
| ELB-001 | python_core | Create Python 3.12 maintenance engine entrypoints for generated HELP lanes. | Move lane logic out of one-off PowerShell into Python modules with argparse, pathlib, JSON/CSV/Markdown outputs, and deterministic exit codes. | EM-B source/tooling patch plan |
| ELB-002 | help_row_generator | Generate complete HELP_TOPIC, HELP_ARTIFACTS, HELP_SECTION, and HELP_LINE rows before apply. | Enforce required numeric/link/count/text fields and reject candidate rows before active append when any field is missing or malformed. | EM-B source/tooling patch plan |
| ELB-003 | schema_contracts | Catalog active HELP field contracts and generated-row invariants. | Declare table-level schemas and validation rules in Python-readable manifests; compare generated rows against active DBF contract reports before staging apply. | EM-B source/tooling patch plan |
| ELB-004 | collision_probe | Repeatable active HELP collision/readback probe. | Classify exact key collisions, backup/report mirrors, and generic marker matches separately so generic text markers do not block apply. | EM-B source/tooling patch plan |
| ELB-005 | runtime_smoke_dotscript | Generate self-contained DotScript runtime smoke files. | Use explicit SETPATH DBF/INDEXES, WORKSPACE OPEN DBF, real recnos or proven indexed lookup; never emit GOTO <n>; never require DO cmdhelp for temporary proof. | EM-B source/tooling patch plan |
| ELB-006 | runtime_execution_contract | Separate prepare-run-review instead of piping script text into datarun. | Python prepares .dts and expected transcript path; user/runtime runs DOTSCRIPT ... OUT; Python reviews transcript. Direct runtime automation can be added only after C++ CLI contract is stable. | EM-B source/tooling patch plan |
| ELB-007 | transcript_review | Review DotScript OUT transcript deterministically. | Treat startup/banner marker as optional for DOTSCRIPT OUT; require active HELP workspace marker, target keys, target recnos, MSG22AE/CANDIDATE markers, and absence of old blank/bad GOTO patterns. | EM-B source/tooling patch plan |
| ELB-008 | cxx_runtime_integration | Define future C++ surfaces for native maintenance proof. | Plan stable commands/APIs for HELP workspace open/readback, generated-key lookup, transcript capture contract, and non-mutating smoke status without changing runtime in EL-B. | EM-B C++ patch plan only after preview review |
| ELB-009 | source_comment_contracts | Preserve and update source-comment usage contracts when implementation patches are authorized. | Any future C++ or Python tool source patch must carry usage/contract comments for SelfDoc harvest and HELP/CMDHELPCHK alignment. | EM-B source/tooling patch plan |
| ELB-010 | boundary_gates | Keep active HELP, CMDHELPCHK, source, latest, CDX, and LMDB gates separate. | Implement explicit gate state in JSON manifests and require separate authorization for each mutation family. | Every future maintenance phase |
| ELB-011 | cross_platform_paths | Make repo-root relative path handling portable. | Use pathlib, repo-root discovery, no hard-coded Windows path separators inside canonical Python logic; Windows absolute paths may appear only in generated local runtime smoke scripts. | EM-B source/tooling patch plan |
| ELB-012 | repeatable_closeout | Standardize lane closeout and support ledger artifacts. | Emit consistent Markdown/JSON/CSV reports, closure ledger, support rules, and savepoint summaries for each generated HELP lane. | EM-B source/tooling patch plan |

## C++ / DotTalk++ Integration Points

- **HELP runtime readback**: Add/standardize non-mutating runtime command/API to read HELP rows by key/recno for maintenance proof.
- **Transcript service**: Continue moving transcript capture into stable C++ service rather than shell piping.
- **DotScript execution contract**: Document and test DOTSCRIPT OUT behavior, script resolution, nesting, and transcript marker boundaries.
- **Workspace path command contract**: Keep SETPATH DBF/INDEXES and WORKSPACE OPEN DBF behavior stable for validation scripts.
- **SelfDoc source comments**: Patch C++ with usage/contract comments whenever command syntax or runtime proof surfaces change.

## Support Rules Carried Forward

1. All repeatable maintenance logic must be implemented in Python 3.12 and/or C++/DotTalk++ runtime code; shell wrappers are transitional convenience only.
2. Generated HELP rows must be complete before active append; numeric/link/count/text fields must be validated against table contracts.
3. Temporary runtime smoke DotScripts must be self-contained and use explicit SETPATH DBF/INDEXES for the active HELP workspace.
4. Temporary proof packages must not copy, edit, or shadow system .dts scripts such as cmdhelp.dts.
5. Runtime proof must not rely on Get-Content piped into datarun unless that stdin contract is explicitly implemented and validated.
6. Python should prepare DotScript and review transcripts; DotTalk++ should execute DOTSCRIPT ... OUT for runtime proof until a stable C++ automation interface exists.
7. Generated runtime scripts must never contain unresolved placeholders such as GOTO <n>.
8. DOTSCRIPT OUT transcript review must not require startup/banner text when command-output markers prove runtime execution.
9. CMDHELPCHK, source mutation, latest-pointer mutation, active CDX rebuild, and active LMDB rebuild remain separate authorization gates.
10. Every future source/tooling patch must preserve source-comment usage contracts and SelfDoc-harvestable provenance.

## Next Gate

`HOLD_OR_AUTHORIZE_PHASE22AE_6_5_10EM_B_CROSS_PLATFORM_HELP_GENERATOR_IMPLEMENTATION_STAGING_SOURCE_PATCH_PLAN`
