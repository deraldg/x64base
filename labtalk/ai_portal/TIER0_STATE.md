# Tier 0 -- generated state projection

    GENERATED FILE. Do not edit; edits are overwritten.
    generator   : labtalk/ai_portal/generate_tier0_state.py
    generated_utc : 2026-12-11T05:04:34Z
    lane        : AIF-082 (6.1)

Before relying on this snapshot, run the generator with --check.

## Tree

    branch        : claude/project-thread-37ax2v
    HEAD          : 295547c1e  (2026-12-10)
    upstream      : unknown
    unpushed      : ? commit(s) ahead of upstream

## Declared target

    updated       : 2026-07-31T18:50:00Z
    section       : NEXT TARGET -- owner ruling 2026-07-31: no single controlling lane

## Handoff

    lane selected : none (use --lane AIF-NNN for an assigned lane)

### Latest dated closeout filename (all lanes; context only)

    file          : SESSION_CLOSEOUT_ODBC_MW0_2026-12-07.md
    commits behind HEAD : 126

## Staleness warnings

- Could not measure: upstream, unpushed count. This projection is INCOMPLETE; do not read the absence of other warnings as health.
- The global dated closeout is 126 commit(s) behind HEAD. Read the assigned lane's handoff and `git log` for its actual state.
- Claim(s) with no intake row, so they read as ABANDONED from HEAD: AIF-192. Same shape as AIF-062/078/080.

## Claimed lanes (newest first)

| AIF | lane | steward | intake row |
| --- | --- | --- | --- |
| AIF-193 | Scheduled maintenance passes concept | member.ai.claude.cowork | yes |
| AIF-192 | TALK command: AI talk mode at the dot prompt (local Ollama, multi-turn) | member.ai.claude.cowork | **MISSING** |
| AIF-189 | DotTalk AI question and AI member-assets survey (BBS peer review) | member.ai.claude.cowork | yes |
| AIF-188 | house talk vs pseudo-chat vocabulary (BBS peer review) | member.ai.claude.cowork | yes |
| AIF-187 | house local AI (Ollama) expansion, local-only | member.ai.claude.cowork | yes |
| AIF-186 | x64base on IBM mainframes (Linux on IBM Z s390x first, z/OS later) | member.ai.claude.cowork | yes |
| AIF-185 | auto_catalog_conversion_option | member.ai.claude.cowork | yes |
| AIF-184 | field_rules_per_database (SYSRULE/SYSRULEBIND, R139 keys, retire bootstrap catalog; SCOPING, review-needed) | member.ai.claude.cowork | yes |
| AIF-183 | x64base MCP server for AI clients (BACKLOG, PROPOSED; number held, work not started) | member.ai.claude.cowork | yes |
| AIF-182 | SET formatting settings (DATE, CENTURY, DECIMALS, FIXED, MEMOWIDTH, MEMOERROR) | member.ai.claude.cowork | yes |
| AIF-181 | source contract tracking for ODBC driver and durable scripts | member.ai.claude.cowork | yes |
| AIF-180 | legacy_memo_files_vfp_dbase | member.ai.claude.cowork | yes |
| ... | 109 older claims omitted | | |

## Sessions, lineage, asides

    live   : none checked in

Aside chains are ordered claims. Parent and birth UTC come from the lineage ledger.

| run | member | parent | born_utc | asides |
| --- | --- | --- | --- | --- |
| project-thread-ss0zn2 | member.ai.claude.cowork | - | - | AIF-193 |
| claude-talk-cmd-20261210 | member.ai.claude.cowork | - | - | AIF-192 |
| claude-talk-20261210 | member.ai.claude.cowork | - | - | AIF-188 -> AIF-189 |
| claude-ollama-20261210 | member.ai.claude.cowork | - | - | AIF-187 |
| claude-mainframe-20261209 | member.ai.claude.cowork | - | - | AIF-186 |
| AIF184-P4-20261208 | member.ai.claude.cowork | - | - | AIF-185 |
| CLAUDE-20261208-RULES | member.ai.claude.cowork | - | - | AIF-184 |
| claude-mcpticket-20261207 | member.ai.claude.cowork | - | - | AIF-183 |
| ... | | | | 77 older run(s) omitted |

Use the source artifacts for detail. Regenerate instead of restating this snapshot.
