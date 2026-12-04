# EK-B Repeatable HELP Generator Hardening Plan

**Status:** `MESSAGE_CATALOG_PHASE22AE_6_5_10EK_B_REPEATABLE_HELP_GENERATOR_HARDENING_PLAN_REPORT_ONLY_GREEN_SUPPORT_PLAN_CAPTURED_IMPLEMENTATION_HELD`

## Scope

EK-B is report-only. It turns the EB-B through EJ-B lane lessons into a repeatable support/hardening plan. It does not implement the generator changes and does not mutate active HELP, CMDHELPCHK, source, latest pointers, CDX, or LMDB.

## Preconditions checked

- EJ-B closeout green status found: 1
- EJ-B savepoint present: 1

## Hardening plan rows

| ID | Area | Required change | Acceptance |
|---|---|---|---|
| EK-001 | candidate-row generator | Add pre-apply structural validation that verifies all HELP_TOPIC, HELP_ARTIFACTS, HELP_SECTION, and HELP_LINE candidate fields are populated according to active table schemas before any active append is allowed. | Report-only preview shows 12/12 proposed rows valid and 0 planned in-place repairs before guarded apply staging. |
| EK-002 | apply staging | Emit an explicit mutation matrix for every package and refuse execution when unauthorized mutation categories are nonzero. | Each package report lists active HELP DBF write, HELP DATA apply, CMDHELPCHK apply, source mutation, latest pointer mutation, and CDX/LMDB rebuild flags. |
| EK-003 | runtime smoke generation | Temporary smoke scripts must use explicit SETPATH DBF/INDEXES and WORKSPACE OPEN DBF rather than nested system DotScript dependencies. | Generated smoke scripts contain SETPATH DBF <repo>\dottalkpp\data\HELP and SETPATH INDEXES <repo>\dottalkpp\data\INDEXES\HELP, and contain no DO cmdhelp. |
| EK-004 | runtime execution model | Split runtime smoke into prepare-script and review-transcript phases; user or harness runs DOTSCRIPT ... OUT explicitly. | Package run does not pipe stdin into datarun; green review requires an existing DOTSCRIPT OUT transcript. |
| EK-005 | runtime script concrete targets | Runtime smoke scripts must substitute concrete target recnos or use a proven runtime search/index expression; placeholder tokens are fatal. | Validation refuses scripts containing <n>, <recno>, TODO, or PLACEHOLDER tokens and reports target recnos 12/12. |
| EK-006 | runtime transcript review | Treat startup/banner markers as optional for DOTSCRIPT OUT transcript review when active workspace and target row markers are present. | Green review requires active HELP workspace marker, target keys, target recnos, MSG22AE/CANDIDATE markers, and absence of old blank/bad GOTO patterns. |
| EK-007 | post-apply validation | Make post-apply DBF readback and runtime smoke mandatory before lane closeout; apply status alone cannot close a HELP lane. | Closeout refuses unless active DBF readback and runtime smoke are both green and savepointed. |
| EK-008 | repair path | Define in-place repair packages as targeted field-update only, with row counts and file sizes monitored and no append allowed. | Repair report shows planned/attempted/readback field updates match, row counts unchanged, file sizes unchanged, rows appended 0. |
| EK-009 | support documentation | Promote EJ-B support rules into a stable support note under docs/messaging before future active HELP apply lanes. | Support note includes no system DTS copying, no nested temporary setup, no stdin-pipe proof, concrete recnos, optional startup marker, and separate CMDHELPCHK/source/latest gates. |
| EK-010 | future implementation gate | Separate this report-only plan from any future implementation package; future generator or source/tool patch must be separately authorized. | EK-B green status sets next gate to implementation-preview/staging report-only, not active mutation. |

## Support rules carried forward

- Temporary validation scripts should set target paths explicitly with SETPATH DBF and SETPATH INDEXES.
- Temporary validation packages should not copy, modify, or depend on system .dts scripts.
- Nested DotScript should not be required for HELP workspace setup in package smoke tests.
- Runtime proof should prefer package-prepared DotScript plus manual or harnessed DOTSCRIPT ... OUT transcript capture.
- Do not pipe Get-Content into datarun as the assumed green path unless that mode is separately proven.
- Generated runtime scripts must contain concrete target recnos or proven search/index logic, never placeholders.
- DOTSCRIPT OUT transcript review should treat startup/banner markers as optional.
- Active HELP apply is not closed until both DBF readback and DotTalk++ runtime smoke are green.
- Field repair packages must be in-place and row-count guarded unless append is explicitly authorized.
- CMDHELPCHK, source, latest pointer, CDX, and LMDB remain separate gates.

## Boundary statement

- Implementation executed by EK-B: 0
- Active HELP DBF write by EK-B: 0
- HELP DATA apply by EK-B: 0
- CMDHELPCHK apply by EK-B: 0
- Source mutation by EK-B: 0
- Latest pointer changed by EK-B: 0
- Active CDX/LMDB rebuild by EK-B: 0

## Next gate

`HOLD_OR_AUTHORIZE_PHASE22AE_6_5_10EL_B_REPEATABLE_HELP_GENERATOR_HARDENING_IMPLEMENTATION_PREVIEW_REPORT_ONLY`

