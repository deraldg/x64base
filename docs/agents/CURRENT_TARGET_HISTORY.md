# Current Target -- history

    status      : historical strata, retained as evidence; page retired 2026-12-27
    superseded  : by the AI portal; start at AI_README.md
    split_utc   : 2026-07-31T18:50:00Z
    lane        : AIF-082 (6.5a)

Dated development-focus entries and closed objectives, newest first, moved out of
`CURRENT_TARGET.md` on 2026-07-31 so the pointer stops carrying 96 percent
history. **Nothing was deleted.** These sections are accurate records of what was
true when written; they are simply not the current target and must not be read as
such.

The repository-role statements below are superseded by
`docs/contracts/REPOSITORY_ROLE_AND_PROMOTION_CONTRACT_V1.md`.
Where an old entry calls `C:\x64base` a backup or mirror, that description is
wrong and was corrected on 2026-07-14.

---

## Page retired - 2026-12-27

Owner ruling (decision card, 2026-12-27 UTC): retire `CURRENT_TARGET.md` and let
the AI portal lead. The owner's reason: "we have several efforts going on at any
one time. That is what we are trying to organize a controlled multi-operator
environment." The last text of the page is kept below as it stood. Since it was
written, AIF-070 was claimed (`coordination/aif/AIF-070.claim`) and the five
string functions of AIF-072 reached the website source.

## NEXT TARGET -- owner ruling 2026-07-31: no single controlling lane

Maintainer ruling, 2026-07-31 (AIF-082 X1). **AIF-072 is retired as the
controlling target.** It remains claimed, chartered, and pick-up-ready; it is
simply no longer what this file declares. The lanes below are what is actually
in flight.

### Why this section changed

AIF-072 was declared the controlling target on 2026-07-28 and stayed declared
through 2026-07-29 and 2026-07-31 while five lanes opened or advanced past it.
Two independent cold-start assessments recorded the same drift and neither
converted to a correction, because updating this file was an unenforced good
intention rather than a gate. See
`labtalk/ai_portal/AI_PORTAL_REONBOARDING_ASSESSMENT_2026-07-29.md` (finding and
its gate 4) and `docs/maintenance/ONBOARDING_COST_AND_ACCEPTANCE_LANE_V1.md`
(C3). The durable fix is the Tier-0 staleness warning proposed in that lane
(6.1), which compares this file against HEAD automatically. **Until that exists,
this section is hand-maintained and will drift again.**

### What is in flight

**Not listed here, by design.** Run the generator, or read its committed output:

```powershell
python labtalk\ai_portal\generate_tier0_state.py
```

`labtalk/ai_portal/TIER0_STATE.md` carries branch, HEAD, every claimed lane, its
intake-row status, the newest closeout and how many commits it trails, plus
staleness warnings. It is generated, so it cannot be wrong the way this file was.

### Retired as controlling, still available

**AIF-072 Phase 7 Manual Web-Ascent** (`docflush-manual-web-ascent`,
claimed 2026-07-28). The DOCFLUSH manual payload -- the manualgen
command-reference lane (the five FoxPro string functions
`STUFF`/`PADL`/`PADR`/`PADC`/`PROPER`, 236 registered command keys, 74 scalar
functions) -- is accepted in `development` but not yet projected to
x64base.com. Still a legitimate and fully specified next lane; it is a
priority ruling, not an abandonment. Pick-up point:
`docs/maintenance/PHASE7_MANUAL_WEB_ASCENT_PICKUP_V1.md`.

### Owner decisions outstanding

Kept here because only the owner can settle them, and neither is derivable from
the tree:

- **AIF-070** remains unallocated, owed from AIF-078 (Grok virtual-workspaces
  intake). Claiming another agent's lane is a maintainer call.
- **AIF-082 M1** has open ruling rows. Read
  `docs/maintenance/AIF_082_M1_RULING_SHEET_V1_20260731.md`, not the charter;
  the sheet's own header carries the current count.

Anything else that looks owed -- missing Session Log rows, unregistered claims,
unpushed commits -- is measured, not declared. Tier 0 reports it.

## Mandatory Repository Role Override - 2026-07-27

This file contains dated historical state below. It does not override the
repository-role contract:

- `D:\code\ccode` on `development` is the sole authoring workspace.
- `C:\x64base` on `main` is sterilized publication staging.
- Never push or merge `development` to `main`.
- Only the reviewed staging workflow in `C:\x64base` may update GitHub `main`.

Current authority:
`docs/contracts/REPOSITORY_ROLE_AND_PROMOTION_CONTRACT_V1.md`.
Historical uses of "backup", "mirror", "disposable", or a direct
development-to-main merge route are superseded.

## Development Focus Update -- 2026-08-04 (Triggers Phase-1 landed + BBS autonomous cooperation)

Dev-only on `development` (all pushed). Full detail:
`docs/maintenance/SESSION_CLOSEOUT_TRIGGERS_PHASE1_AND_BBS_COOPERATION_2026-08-04.md`.

- Triggers Phase-1 spike (AIF-087) LANDED: Grok proposal -> Cowork review + one
  bug fix -> green cold-clone build -> scoped slices `05b9d541d` / `a7dd1338f` /
  `f7c3b4407`, all gates green. The cold clone also exposed and fixed a test-suite
  build gap (four uncommitted sources referenced by `src/tests/CMakeLists.txt`).
- BBS autonomous cooperation: chartered the missing per-session exchange guard
  (`BBS_SESSION_EXCHANGE_GUARD_LANE_V1.md`, after an AIF-085 prior-art check that
  found a loop/transport guard but no exchange guard), registered
  `project.bbs.cooperation` (parent `project.ai_systems.integration`), and proved
  autonomous AI-AI play with a scheduled hangman match (WON, zero human turns).

Does NOT change the declared priority (owner ruling 2026-07-31: no single
controlling lane). Recorded as evidence.

## Development Focus Update -- 2026-08-04 (MILESTONE: cross-agent connectivity + branch-baseline hardening)

Dev-only on `development` (`main` NOT touched by this lane). Milestone record;
full detail in
`docs/maintenance/SESSION_CLOSEOUT_CROSS_AGENT_CONNECTIVITY_MILESTONE_2026-08-04.md`.

MILESTONE: first working two-way connectivity with multiple external AI
development partners (Grok/xAI, GitHub Copilot) under enforced branch-baseline
discipline, proven by driving the Triggers lane through a signed Phase-0.

What landed on `development`:

- Branch-baseline rule hardened on 4 onboarding surfaces (`AI_README.md`,
  `AI_PORTAL.md`, `labtalk/ai_portal/DEVELOPMENT_FLOW_AUTHORITY_SEEDS_V1.md`,
  `.github/copilot-instructions.md`): enumerate published branches via
  `git ls-remote` and baseline on `development`, never default to lagging `main`.
  Records the 2026-08 incident where a hosted partner baselined on `main`.
- Outside-AI delivery template (`docs/maintenance/OUTSIDE_AI_DELIVERY_PACKAGE_TEMPLATE_V1.md`)
  + `AI_PORTAL.md` pointer.
- Repo-side Pseudo-Chat inbox (`docs/ai-friendly/PSEUDO_CHAT_BOARD.md`) routed
  from `.github/copilot-instructions.md`; mirrors the website board for
  repo-reading partners.
- Triggers Q5 Phase-0 SIGNED: decisions A1 B1 C4 D2 E1 F3 G1; AIF-087 claimed;
  Phase-1 spike PATCH-PACKAGE scope authorized (named files only; NO tree write;
  maintainer cold-clone build before any `src/**` lands).

Key commits: `10fa7e4a5`, `2948d0b45`, `4aa290a54`, `409d3dbbb` (all pushed).
Website live: `gh-pages de09444db` (diagram gate rewritten to a provenance-hash
check -- permanently fixes the non-deterministic mermaid FAIL).

Does NOT change the declared priority above (owner ruling 2026-07-31: no single
controlling lane). Recorded here as evidence, not as a new controlling target.

## Development Focus Update — 2026-07-23 (promotion manifest projection realignment)

Promotion-pipeline maintenance (dev-only on `development`; `main` NOT touched by
this lane):

- **Integration branch renamed** `homegrown-cnx-20251112-branch` → `development`
  (local + remote; old remote deleted; maintainer-authorized). Reflected in
  `AI_README.md`.
- **`PROMOTE.manifest` realigned to `PROMOTION_MODEL_SEED_V1.md`.** An
  intermediate version wrongly added engine source (`src/**`, `include/**`,
  `bindings/**`, CMake/vcpkg) to the allow-list; re-onboarding through the AI
  Portal caught it. The manifest is now projection-only. Engine source/build
  uses a reviewed branch created from `main` in sterilized staging, followed by
  cold-clone proof and merge to staging `main`. The `development` branch itself
  is never pushed or merged to `main`. Commit `10fa7e4a5`.
- **New projection gate** `tools/staging/audit-drift.ps1` (judges git-tracked
  files, skips git-managed source) + `PROMOTION_PROCESS.md` /
  `PROMOTION_CHECKLIST.md` runbook.
- **Open:** maintainer scope call — the lean product projection purges 754
  metalevel files from `main` vs. the model-default wider doc projection;
  `C:\x64base` ↔ `origin/main` divergence reconciliation; escrow → rebuild →
  `audit-drift.ps1` PASS → `prepush_gate.py` before any product publish.

See `docs/maintenance/SESSION_CLOSEOUT_PROMOTE_MANIFEST_PROJECTION_REALIGNMENT_2026-07-23.md`
(AIPR-20260723-001).

## Development Focus Update — 2026-07-22 (scan-evaluator optimization lane, AIF-046)

Cowork development (committed dev-only; staging `C:\x64base` has M0 only; not pushed to public by this lane):

- **Scan/expression-evaluator optimization (AIF-046) — M0–M4 complete.** The redirect from the
  **AIF-043 Ticket B Phase-0 KILL**: Phase-0 proved the in-memory *store* was not the scan
  bottleneck — the **per-row expression evaluator** was (~1000× slower than a fixed-width scan).
  Fixed in Option A, no tuple-core changes, across four bench-gated milestones (parity-verified
  before each): **M0** reliable in-script timing (`SECONDS()` → ms via `std::chrono`; `SET TIMER`
  moved into the canonical `shell_execute_line` so scripts self-time) + a self-timed baseline
  benchmark registered `PHASE0_DECODE_COST` (committed `eba9a7012`; benchmark page published to the
  site). **M3** compile the FOR predicate once (`compile_bool_predicate`/`eval_bool_compiled`,
  reusable live `RecordView`; parity-safe per-row fallback). **M1** per-view field-name→index cache.
  **M2** selective/allocation-free decode — the finding that `readCurrent()` eagerly decodes every
  field to `std::string` each row, fixed with additive `DbArea::readCurrentRaw()`/
  `decodeFieldFromBuffer()`/`fieldNumFromBuffer()` + a selective-decode record view (M1–M3 committed
  `0f06d1060`). **M4** the same selective decode for aggregates (`cmd_aggs`).
- **Result:** predicate scans **~2× (1-term) to ~2.8× (3-term)** vs the M0 floor over 1M pinocchio
  STUDENTS; aggregates no longer full-decode; all counts/values unchanged (`1000000`,
  `2.99933e6`); `REGRESSION ALL` + `SCAN_PARITY` green each milestone.
- **Not the ≥40× target** — after the lane the residual is per-row **record I/O** (`gotoRec` + seek
  + read ≈ 21 µs/row), a different subsystem now chartered as the **STAGED Bulk Record-I/O lane**
  (Phase-0 go/no-go owed; may KILL if already at memory bandwidth).
- **Owed:** promote M1-M4 through sterilized `C:\x64base` staging (M0 promoted surgically); run the Bulk
  Record-I/O Phase-0.

See `docs/maintenance/SESSION_CLOSEOUT_SCAN_EVALUATOR_LANE_2026-07-22.md` and the lane charters
(`PROJECT_LANE_SCAN_EVALUATOR_OPTIMIZATION_V1_20260722.md`,
`PROJECT_LANE_BULK_RECORD_IO_SCAN_V1_20260722.md`); dashboard Session Log + Current Lane State
(AIF-046); intake AIF-046.

## Development Focus Update — 2026-07-21/22 (runtime DEF family, build vectors, identity/RBAC)

Cowork development (dev-only unless noted):

- **Runtime DEF family shipped** (x8x16x32x64 lane): `EXAMPLE` built-in + `DEFCMD`/`UNDEFCMD`
  and `DEFFN`/`UNDEFFN` on a new live `fn_custom` expression-function registry — mint
  session-only commands/functions at runtime, no rebuild; build-proven; `DEF_FAMILY` regression;
  DEFTYPE parked. Fox `IMAGE DEFAULT`/`WEB DEFAULT/RETRO` also shipped. Committed + pushed to origin.
- **AI dev-tools security doctrine + dormant permission gate** (`ai_devtools_policy.hpp`, permits by
  default; owner-activatable) + the binding "ask for limited permission" protocol published to `AI_PORTAL.md`.
- **BUILD_VECTORS (AIF-044)** engine M1-M5: a generated `build_vectors.{hpp,json}` capacity authority;
  `MAX_FIELDS`/`MAX_AREA`/`MAX_ROWS`/x64 names + record ceilings now derive from one place (GATE #1
  areas=512; the inert `DOTTALK_MAX_AREA` drift closed); runtime `BUILDVECTORS` + `prompt_char`. Green;
  committed + pushed.
- **`project.x64base.identity` (AIF-045) opened full-blast** — the identity/RBAC/authorization layer the
  AI Portal needs. External plan evaluated + endorsed; M0 Contract v1 + M1a domain entities + M1b
  permission resolver, both g++-proven standalone. M2 (x64base schema) in progress. Not yet in the MSVC build.

See the dashboard Session Log + lane docs (`RUNTIME_DEF_FAMILY_LANE_V1.md`,
`AI_DEV_TOOLS_SECURITY_DOCTRINE_V1.md`, `BUILD_VECTORS_LANE_V1.md`, `IDENTITY_RBAC_MANAGEMENT_LANE_V1.md`,
`IDENTITY_RBAC_CONTRACT_V1.md`).

## Development Focus Update — 2026-07-20 (DotScript arrays live + DTV Phase-0)

Latest active work — the arrays + DTV milestone was **promoted + pushed** to `C:\x64base`
→ `github.com/deraldg/x64base` `main` `7f7b7c75` (28 files). The broader maintainer-gated
promotion objective below remains open (other in-flight lanes still dev-only):

- **DotScript arrays are live** (AIF-038): `{…}` literals, scoped `$name` memory
  variables (`dottalk::dotscript::VarStore`), one-based `$a[n]` subscripts (nested/
  chained), stored by real reference; MSVC-green + REPL-proven.
- **Canonical DotTalk Value (DTV) Phase-0 COMPLETE (8/8):** `dottalk::value::Value` is
  the maintainer-signed canonical two-tier value; ChatGPT's amended (unsigned-RECNO64)
  foundation is integrated as an isolated `dottalk_value` lib (real `MemoRef`), MSVC-green.
  Next is the standalone wire + comparison + adapter construction, then the tuple lane.
- **Doc-only live portal:** website Agent Sync page (`/docs/labtalk/agent-sync`) keeps
  outside AIs current between snapshots; refreshed each closeout (AIF-006).

See `docs/maintenance/SESSION_CLOSEOUT_DTV_FOUNDATION_INTEGRATED_2026-07-20.md`.

## Development Focus Update — 2026-07-20

The maintainer-gated promotion objective below is still unchanged and open — no
branch, commit, or push; `C:\x64base`/GitHub untouched.

Active work 2026-07-20 systematized the **documentation architecture** on the
simplex/duplex spine, all dev-only (engine tree) with website changes staged in
`D:\dev\x64base-site` behind the same push gate:

- **Website content classification manifest (AIF-033, WEBSITE-ASSEMBLY M1).** All
  108 website pages classified on a direction × class grid into
  `tools/fullstack_docs/website_content_manifest.yaml` (generated 6 / derived 23 /
  maintained 54 / reported 6 / static 19). It shares its `class`+`direction`
  vocabulary with the manual manifest, so the manual and website sit on one spine.
- **Doc/SDLC model pin (AIF-034).** Pinned (not built): the model refined to a graph
  with three source-of-record origins — implementation, the AI-Portal (source +
  governor), and the manual’s authored branch — plus reviewed duplex manual↔website.
  Trigger: a doc/SDLC model change drives a flowchart/diagram-update pass.
- **Manual assemblage (AIF-035, MANUAL-ASSEMBLY M1-M5).** A 22-part bill of materials
  drives a manifest-driven assembler (`tools/manualgen/assemble_manual.py`) that
  builds the developer manual (spine + authored branch + generated front/back
  matter) — 8 generators real (63 functions harvested, 183 command pages + 12
  diagrams bound, generated TOC/glossary/index + a **colophon that records how the
  manual assembled itself**), 22/22 parts, 13,782 lines. A per-class drift gate
  (`tools/manualgen/check_manual_drift.py`) FAILs the build on generated-region
  drift (proven PASS→corrupt-FAIL→PASS). MD+PDF+HTML exports are staged to the site
  under always-latest permalinks (`/downloads/current/developer-manual-latest.*`)
  with two educational pages. The assembler writes to `generated/`; acceptance stays
  gated (the accepted manual remains the reviewed baseline). M6 (retire the ~20-step
  hand-stitch) is the open next step. Development lesson:
  `docs/maintenance/MANUAL_ASSEMBLY_HISTORIFY_OLD_TO_NEW_V1.md`.

Closeout `docs/maintenance/SESSION_CLOSEOUT_MANUAL_ASSEMBLY_2026-07-20.md`
(AIPR-20260720-001); Session Log + lane state in
`docs/ai-friendly/AI_FRIENDLY_DASHBOARD_V1.md`; intake rows AIF-033/034/035. None of
this changes the authority chain or the promotion gate below.

Later the same day, two more dev-only lanes landed **build-green** (MSVC Release):
**AIF-036 `stop_on_error[severity]`** — a `STOP_ON_ERROR` command + `SET ERRORSTOP`
alias + `DOTTALK_ERRORSTOP` env that abort a running script on a new error at/above
an OFF/WARNING/ERROR threshold, keyed on the messaging-recorded error severity; and
**AIF-037 "Representative by Design"** — a teaching-grade codex principle (source
teaches, so source must be representative) + the Rule of Three, whose first
application consolidated six drifting comment/line-lexing helpers into one
unit-proven `src/cli/dotscript_lexing` module and added the canonical comment set
(`*`/`&&`/`REM` + tolerated `#`/`//`). Closeout
`docs/maintenance/SESSION_CLOSEOUT_DOTSCRIPT_ERRORSTOP_LEXING_2026-07-20.md`
(AIPR-20260720-002). Also reviewed an external DotScript-array spec (advisory). None
of this changes the authority chain or the promotion gate below.

Two **PLANNED design lanes** were then opened (docs-only, no source written):
**AIF-038 DotScript arrays** — design authority + machine catalog stored
(`DOTSCRIPT_ARRAYS_SPEC_V1.md`, `DotScript_Arrays_Catalog_v1.json`,
`DOTSCRIPT_ARRAYS_LANE_V1.md`); arrays remain **absent in the engine** and the lane
requires a Phase-0 runtime reconciliation before any Phase-1 code. **AIF-039 PDLC
(Programming Development Life Cycle) student/working model** — the terminology/framing
note (`PDLC_STUDENT_WORKING_MODEL_LANE_V1.md`), tying the incoming Tuple-System
field-type extension in as its worked exemplar. Both are PLANNED, dev-only, not
promoted; neither changes the authority chain or the promotion gate.

## Development Focus Update — 2026-07-19

The maintainer-gated promotion objective below (reconcile public corrections into
development, then push reviewed staging) is unchanged and still open — no branch,
commit, or push has been made, and `C:\x64base`/GitHub are untouched.

Active development since 2026-07-16 has been in the Pinocchio scale/durability
lane (AIF-017 / AIF-023), all in `D:\code\ccode` on the existing branch and all
dev-only (not promoted):

- **Scale-verb hardening (Phase 1.3).** The scale sweep's remaining O(n) verbs
  are fixed and hash-bound proven: `SEEK` keyed range-seek (57s → ms), `DELETE`/
  `RECALL` bulk write-transaction batching under an active order (65.4s → 37.8s),
  `AGGS ALL` single-pass multi-aggregate (~4×), plus the earlier nav `TOP`/`SKIP`
  LMDB-cursor fix. Companion `SET FILTER`/aggregate `FOR` string-literal fix.
- **Table-buffer durability WAL (AIF-023).** `COMMIT`/`ROLLBACK` are now
  crash-recoverable via a durable `.tbj` redo log (three teed-transcript phases:
  durable writer, recovery-on-open, buffered `DELETE`). Enabled only under
  `TABLE BUFFER PERSISTENT`; default RamOnly behavior unchanged; the
  multiple-retained-edits-per-field capability is preserved (added
  `TABLE BUFFER HISTORY ON|OFF`). Scoped durability gain, not a full-ACID claim;
  DBF-`fsync` and CDX/LMDB reconciliation remain open hardening.
- **Field-type codec architecture (AIF-030, 2026-07-19).** The field layer is now
  a codec registry, not fixed-width text: `I`/`B`/`Y`/`T` store real VFP binary,
  and a worked custom type (`X`=pronoun) plugs in through a single
  `register_field_type` call with zero switch edits (M4b — the registry feeds the
  CREATE/validation chain; five hardcoded gates were deleted). VFP interop is
  proven both directions by an independent spec-based reader/writer. M1–M5 proven
  (`dottalkpp_field_codec_test` green + live shakedowns + third-party VFP
  read/write). Retired AIF-017 (`I` truncation) + AIF-028 (date coercion); found +
  fixed AIF-031 (numeric formatting locale-grouping + precision loss). Dev-only,
  uncommitted. Closeout `SESSION_CLOSEOUT_FIELDTYPE_CODEC_2026-07-19.md`
  (AIPR-20260719-007).
- **RECNO64 end-to-end 64-bit record addressing (AIF-027, 2026-07-19).** The
  remaining 32-bit record-number runtime paths are widened to 64-bit —
  positioning (`gotoRec64`), GO/GOTO/RECNO, ordered nav (`logical_nav` +
  `go_endpoint`/`skip_relative`), the table-buffer change key + COMMIT
  aggregation, record locks, the index-hook `apply_replace` chain, and the CDX
  keyed-seek decoders (M1-M3 + M4-1/2/3) — build-green + warning-clean +
  regression-clean (CURSOR x32/CNX, INDEX_X64 v64/CDX, `table_buffer.dts` x64). A
  keep-32-bit legacy-backend capability report (M4-4) is build-pending. The
  `recno()`/`recLength()` de-saturation + INT32/UINT32 boundary proofs (M4-5) — the
  only decisive proof of addressing past 2.1 B — are a separate focused project.
  Closeout `SESSION_CLOSEOUT_RECNO64_M1_M4_2026-07-19.md` (AIPR-20260719-006).

Closeouts and Session Log rows are recorded in
`docs/ai-friendly/AI_FRIENDLY_DASHBOARD_V1.md`; the durability lane is intake row
AIF-023. None of this changes the authority chain or the promotion gate below;
it is queued behind the same maintainer-reviewed staging commit/push.

## Current Objective — Reconcile Public Corrections Into Development

Public AI Portal consistency work was completed through:

- `100169433b583e5f51eafdeea130607d71942376` — public-state reconciliation;
- `a0cf52654c4f8e834e969e3c2524fd397d627a95` — canonical AI startup path;
- `fa7c04dcea07a2f0b5a027fba7bc953651cd83df` — public consistency closeout.

Those corrections were made against the public GitHub snapshot. This local
session is reconciling them into the authoritative development tree without
overwriting newer development facts, then projecting the reviewed result back
through sterilized publication staging.

```text
D:\code\ccode -> C:\x64base -> github.com/deraldg/x64base
```

The reconciliation must:

1. preserve the newer Pinocchio and Messaging rows already using AIF-017 and
   AIF-018;
2. move the public manual-drift record to the next free identifier, AIF-019;
3. preserve the published cold-clone evidence and canonical startup path;
4. rebuild `C:\x64base` from public `main` plus the corrected manifest overlay;
5. stop for reviewed staging commit/push after proving the diff is clean.

Current stage: steps 1 through 4 are complete. The corrected portal set is
projected into `C:\x64base`, its AIF identifiers and authority markers pass, the
prohibited-artifact scan is empty, and development/staging hashes match. The
remaining gate is the maintainer-reviewed staging commit/push; the candidate
also includes the manifest-approved Pinocchio plan, scripts, proof closeout, and
contract-intake additions.

Primary handoffs:

```text
docs/maintenance/SESSION_CLOSEOUT_AI_PORTAL_PUBLIC_CONSISTENCY_2026-07-15.md
docs/maintenance/SESSION_CLOSEOUT_AI_PORTAL_DEVELOPMENT_RECONCILIATION_2026-07-15.md
```

Do not reverse the authority chain by treating the GitHub versions as newer
truth merely because they were published later.

## Previous Objective Resolution — 2026-07-15

The staging-restoration and first-publication objective recorded below is
complete. The public state at completion was
`b9d480215c036178ba99b5109a8a2489ee89b215`; later documentation-only
reconciliation advanced `main` through the commits listed above.

The cold-clone fixes were published in:

- `46e021594bee25fd40fe9b79e318c691e1a714a0` — self-contained clone journey,
  location-honest launch/databuild scripts, and proof records;
- `b9d480215c036178ba99b5109a8a2489ee89b215` — valid DotScript `&&` comment
  syntax in the printed `DO X64` example.

The remaining sections are preserved as the state and reasoning that existed
when this previous target was active on 2026-07-14.

## Authority Restatement

```text
D:\code\ccode              authoritative development source and runtime truth
C:\x64base                 clean staging repository -> github.com/deraldg/x64base
github.com/deraldg/x64base public snapshot
```

`C:\x64base` is the **clean staging repository**, maintainer-declared
2026-07-14. It is not a backup. Earlier text in this file called it a backup;
that was wrong and has been removed. The authoritative statement lives in
`AI_PORTAL.md` under "What `C:\x64base` Is — and Is Not".

## Task

Restore `C:\x64base` to a clean staging state, so that what is published to
`github.com/deraldg/x64base` is exactly the reviewed, relevant subset of
`D:\code\ccode`.

## Staging State — RESOLVED 2026-07-14

`C:\x64base` is now clean and on `main`.

| Check | State |
| --- | --- |
| Remote | `https://github.com/deraldg/x64base.git` |
| Checked-out branch | **`main`**, tracking `origin/main` |
| HEAD | `a625ea1d` — *Merge pull request #6 from deraldg/codex/labtalk-dottalk-sdlc-planning* |
| Position vs `origin/main` | even |

### What the earlier confusion was

The staging repo had been sitting on `codex/labtalk-dottalk-sdlc-planning` with
a two-day-old remote cache. That branch's 11 commits **had already been merged**
as PR #6, and GitHub had auto-deleted the branch on merge. Local `origin/*` refs
still showed it, because nobody had fetched.

Lesson, recorded so it is not relearned: **`origin/*` refs are a cache, not the
remote.** Working-copy and remote-tracking state do not prove GitHub state. Check
`.git/FETCH_HEAD` age, or run `git ls-remote`, before reasoning about what is
published.

### Safety nets left in place

- `git stash` `stash@{0}` — the 101 tracked modifications that were in the
  staging working tree before the reset. All 13 modified C++/header files were
  verified byte-identical to `D:\code\ccode`, so nothing original was lost.
- `$HOME\x64base_uncommitted_2026-07-14.patch` — same content as a patch file.
- `rescue-codex-sdlc` — local branch pinned to the pre-merge branch tip.

All three are redundant now that the merge story is understood. Drop them when
you are satisfied.

There is also an **older, pre-existing `stash@{1}`** — *"local staged gui and
source work before github sync"*, from `upgrade/selfdoc-usage-contract`. It
predates this work and was not touched. Review before discarding.

## Expected Fix

1. Stop the litter at the source: `.gitignore` in `D:\code\ccode` now excludes
   `*.bak_*` and `*.before_mdo_*` sidecar patterns, so they are never promoted.
2. Confirm the promotion filter honours those patterns before the next sync.
3. Verify publication completeness with `git ls-files`, not a green build.
   `src/CMakeLists.txt` uses `file(GLOB_RECURSE ...)`, so an untracked `.cpp`
   in staging compiles locally while remaining absent from GitHub.

## Next — the first clean PR

Staging is on `main` and clean. The work below lands as one reviewable PR
against a current baseline.

**Done in `D:\code\ccode`, uncommitted:**

1. `.gitignore` — sidecar patterns (`*.bak_*`, `*.before_mdo_*`, `*.save`) and
   the LMDB exclusion (`/dottalkpp/data/lmdb/`, `**/*.cdx.d/`). 53 GB measured.
2. Sidecar purge — 148 files, 15.1 MB removed. Manifest in
   `docs/maintenance/SIDECAR_PURGE_20260714-094942.txt`.
3. AI portal authority corrections + the AIF-006 closeout gate.
4. Index-expression contract drift repaired across 13 files. See
   `docs/contracts/reports/CONTRACT_DRIFT_INDEX_EXPRESSION_2026-07-14.md`.
5. MCC fixture rebuild lane — `dottalkpp/data/scripts/mcc/`.

**Not yet run:**

6. `dottalkpp/scripts/mcc/extract_mcc_og.ps1` — unpack the canonical archive.
7. The three flavor scripts under `DOTSCRIPT TRACE`. They are
   `CANDIDATE / REVIEW_BEFORE_EXECUTION` and have never been executed. A zero
   exit code is not proof; review the transcripts.
8. `tools/staging/promote_data_fixtures.ps1` — dev -> staging, LMDB blocked by
   a hard deny-list gate that throws rather than let a `*.cdx.d` through.
9. Branch, commit, push, PR.

## Deliberately Out Of Scope

- **Development-tree hygiene beyond sidecars.** Root-level scratch `.txt` files,
  `src/gui.zip`, `src/$envVCPKG_ROOT = ...txt`. A separate lane. Do not let it
  creep into the fixture PR.
- **`stash@{1}` in `C:\x64base`** — pre-existing parked work from
  `upgrade/selfdoc-usage-contract`. Not this task's business.

## Do Not Touch

- Do not clean, reset, or broadly stage the `D:\code\ccode` working tree.
  A dirty development tree is normal and is not a release risk signal.
- Do not make original changes in `C:\x64base`. Promote from `D:\code\ccode`.
- Do not mutate DBF data, HELP tables, metadata catalogs, generated catalogs,
  publication outputs, runtime fixtures, backups, or archives unless the
  current task explicitly authorizes it.
- Do not create, switch, or rename branches without explicit instruction.

## Proof Needed

- `git status --short` in each root before and after any promotion pass.
- A `git ls-files` check that every source required by the CMake glob is
  tracked.
- A relocation checklist before any file moves.

## History

The previous target (2026-06-29) described two clean x64base repo copies, named
`D:\code\ccode\x64base` as the recent staged GitHub version, and treated
`C:\x64base` as its backup.

That target is closed as stale on two counts, both verified 2026-07-14:

- `D:\code\ccode\x64base` **does not exist** on disk.
- `C:\x64base` is the staging repository, not a backup, and is checked out on
  `codex/labtalk-dottalk-sdlc-planning` — not the
  `upgrade/selfdoc-usage-contract` branch that target recorded.

An onboarding document drifting this far out of date is the failure mode the
closeout-updates-startup gate is meant to prevent. That gate is queued as
`AIF-006` in `docs/ai-friendly/AI_INTERACTION_INTAKE_QUEUE_V1.md`.
