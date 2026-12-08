# Tier 0 -- generated state projection

    GENERATED FILE. Do not edit; edits are overwritten.
    generator   : labtalk/ai_portal/generate_tier0_state.py
    generated_utc : 2026-12-08T00:52:04Z
    lane        : AIF-082 (6.1)

Before relying on this snapshot, run the generator with --check.

## Tree

    branch        : development
    HEAD          : 456e76c99  (2026-12-07)
    upstream      : df650dcd9
    unpushed      : 2 commit(s) ahead of upstream

## Declared target

    updated       : 2026-07-31T18:50:00Z
    section       : NEXT TARGET -- owner ruling 2026-07-31: no single controlling lane

## Handoff

    lane selected : none (use --lane AIF-NNN for an assigned lane)

### Latest dated closeout filename (all lanes; context only)

    file          : SESSION_CLOSEOUT_ODBC_MW0_2026-12-07.md
    commits behind HEAD : 13

## Staleness warnings

- Untracked closeout(s): SESSION_CLOSEOUT_AIF171_PHASE8_REPAIR_PLAN_2026-10-15.md, SESSION_CLOSEOUT_AIF171_PHASE8_M4_PLAN_2026-10-15.md (+16 more).
- The global dated closeout is 13 commit(s) behind HEAD. Read the assigned lane's handoff and `git log` for its actual state.
- 2 commit(s) are unpushed and invisible to a clone.

## Claimed lanes (newest first)

| AIF | lane | steward | intake row |
| --- | --- | --- | --- |
| AIF-182 | SET formatting settings (DATE, CENTURY, DECIMALS, FIXED, MEMOWIDTH, MEMOERROR) | member.ai.claude.cowork | yes |
| AIF-181 | source contract tracking for ODBC driver and durable scripts | member.ai.claude.cowork | yes |
| AIF-180 | legacy_memo_files_vfp_dbase | member.ai.claude.cowork | yes |
| AIF-179 | identity-catalog-write-gate | member.ai.claude.cowork | yes |
| AIF-178 | wal-snapshot-s0 | member.derald | yes |
| AIF-177 | x64base-odbc | member.ai.codex | yes |
| AIF-176 | bbs-exchange-guard | member.ai.claude.cowork | yes |
| AIF-175 | command-provenance-search-limiter | member.ai.claude.cowork | yes |
| AIF-174 | regression-process-groups-output | member.ai.codex | yes |
| AIF-173 | repeatable-demos | member.ai.claude.cowork | yes |
| AIF-172 | x64-memo-slot-predicate-one-owner | member.ai.claude.cowork | yes |
| AIF-171 | guarded-help-store-refresh | member.ai.codex | yes |
| ... | 101 older claims omitted | | |

## Sessions, lineage, asides

    live   : 2026-07-31_cowork_bbs_agency_legs  (member.ai.claude.cowork)  [stale, reapable]
    live   : AIPR-20260729-001  (member.ai.claude.cowork)  [stale, reapable]
    live   : CODEX-20261203-ODBC-009  (member.ai.codex)  [stale, reapable]
    live   : CODEX-20261204-ODBC-019  (member.ai.codex)  [stale, reapable]
    live   : CODEX-20261205-AIF177-T27  (member.ai.codex)  [stale, reapable]
    live   : CODEX-20261206-AIF177-MW0  (member.ai.codex)  [stale, reapable]
    live   : CODEX-20261207-AIF177-MW0-CLOSEOUT  (member.ai.codex.local)  [stale, reapable]
    live   : COWORK-20260818-001  (member.ai.claude.cowork)  [stale, reapable]
    live   : COWORK-20260821-002  (member.ai.claude.cowork)  [stale, reapable]
    live   : COWORK-20260826-001  (member.ai.claude.cowork)  [stale, reapable]
    live   : DECLARED-CAPABILITY-VALIDATOR-20260730  (member.ai.claude.cowork)  [stale, reapable]
    live   : DOCFLUSH-20261013-002  (member.ai.codex)  [stale, reapable]

Aside chains are ordered claims. Parent and birth UTC come from the lineage ledger.

| run | member | parent | born_utc | asides |
| --- | --- | --- | --- | --- |
| claude-setfmt-20261207 | member.ai.claude.cowork | - | - | AIF-182 |
| claude-srccontract-20261205 | member.ai.claude.cowork | - | - | AIF-181 |
| CLAUDE-20261204-FPT | member.ai.claude.cowork | - | - | AIF-180 |
| CLAUDE-20261203-OI049 | member.ai.claude.cowork | - | - | AIF-179 |
| AIFGEN-20261202-165945 | member.derald | - | - | AIF-178 |
| CODEX-20261201-ODBC-001 | member.ai.codex | - | - | AIF-177 |
| AIFGEN-20261130-132757 | member.ai.claude.cowork | - | - | AIF-176 |
| CLAUDE-20261126-ONBOARDING-FIXES | member.ai.claude.cowork | - | - | AIF-175 |
| ... | | | | 70 older run(s) omitted |

Use the source artifacts for detail. Regenerate instead of restating this snapshot.
