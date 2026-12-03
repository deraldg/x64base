# Tier 0 -- generated state projection

    GENERATED FILE. Do not edit; edits are overwritten.
    generator   : labtalk/ai_portal/generate_tier0_state.py
    generated_utc : 2026-12-03T00:59:58Z
    lane        : AIF-082 (6.1)

Before relying on this snapshot, run the generator with --check.

## Tree

    branch        : development
    HEAD          : ba8a6085a  (2026-12-02)
    upstream      : 7bfc174ac
    unpushed      : 11 commit(s) ahead of upstream

## Declared target

    updated       : 2026-07-31T18:50:00Z
    section       : NEXT TARGET -- owner ruling 2026-07-31: no single controlling lane

## Handoff

    lane selected : none (use --lane AIF-NNN for an assigned lane)

### Latest dated closeout filename (all lanes; context only)

    file          : SESSION_CLOSEOUT_ODBC_SQLSEL_EXTRACTION_2026-12-02.md
    commits behind HEAD : 3

## Staleness warnings

- Untracked closeout(s): SESSION_CLOSEOUT_AIF171_PHASE8_REPAIR_PLAN_2026-10-15.md, SESSION_CLOSEOUT_AIF171_PHASE8_M4_PLAN_2026-10-15.md (+16 more).
- The global dated closeout is 3 commit(s) behind HEAD. Read the assigned lane's handoff and `git log` for its actual state.
- Claim(s) with no intake row, so they read as ABANDONED from HEAD: AIF-178. Same shape as AIF-062/078/080.
- 11 commit(s) are unpushed and invisible to a clone.

## Claimed lanes (newest first)

| AIF | lane | steward | intake row |
| --- | --- | --- | --- |
| AIF-178 | wal-snapshot-s0 | member.derald | **MISSING** |
| AIF-177 | x64base-odbc | member.ai.codex | yes |
| AIF-176 | bbs-exchange-guard | member.ai.claude.cowork | yes |
| AIF-175 | command-provenance-search-limiter | member.ai.claude.cowork | yes |
| AIF-174 | regression-process-groups-output | member.ai.codex | yes |
| AIF-173 | repeatable-demos | member.ai.claude.cowork | yes |
| AIF-172 | x64-memo-slot-predicate-one-owner | member.ai.claude.cowork | yes |
| AIF-171 | guarded-help-store-refresh | member.ai.codex | yes |
| AIF-170 | ddict-data-repair | member.ai.codex | yes |
| AIF-169 | cascade_differential | member.ai.claude.cowork | yes |
| AIF-168 | Engine performance: per-row cost reduction + parallel read-only scans | member.ai.claude.cowork | yes |
| AIF-167 | Pinocchio Phase 3: relational shakedown (REL/ENUM + SQLsel + transactional DML via indexes) | member.ai.claude.cowork | yes |
| ... | 97 older claims omitted | | |

## Sessions, lineage, asides

    live   : 2026-07-31_cowork_bbs_agency_legs  (member.ai.claude.cowork)  [stale, reapable]
    live   : AIPR-20260729-001  (member.ai.claude.cowork)  [stale, reapable]
    live   : CODEX-20261202-ODBC-008  (member.ai.codex)
    live   : COWORK-20260818-001  (member.ai.claude.cowork)  [stale, reapable]
    live   : COWORK-20260821-002  (member.ai.claude.cowork)  [stale, reapable]
    live   : COWORK-20260826-001  (member.ai.claude.cowork)  [stale, reapable]
    live   : DECLARED-CAPABILITY-VALIDATOR-20260730  (member.ai.claude.cowork)  [stale, reapable]
    live   : DOCFLUSH-20261013-002  (member.ai.codex)  [stale, reapable]

Aside chains are ordered claims. Parent and birth UTC come from the lineage ledger.

| run | member | parent | born_utc | asides |
| --- | --- | --- | --- | --- |
| AIFGEN-20261202-165945 | member.derald | - | - | AIF-178 |
| CODEX-20261201-ODBC-001 | member.ai.codex | - | - | AIF-177 |
| AIFGEN-20261130-132757 | member.ai.claude.cowork | - | - | AIF-176 |
| CLAUDE-20261126-ONBOARDING-FIXES | member.ai.claude.cowork | - | - | AIF-175 |
| CODEX-20261121-REGRESSION | member.ai.codex | - | - | AIF-174 |
| COWORK-20261022-001 | member.ai.claude.cowork | - | - | AIF-173 |
| AIFGEN-20261020-131238 | member.ai.claude.cowork | - | - | AIF-172 |
| CODEX-20261013-HELP-REFRESH-001 | member.ai.codex | - | - | AIF-171 |
| ... | | | | 66 older run(s) omitted |

Use the source artifacts for detail. Regenerate instead of restating this snapshot.
