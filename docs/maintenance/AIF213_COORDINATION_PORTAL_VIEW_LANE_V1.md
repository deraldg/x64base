# AIF-213 -- The coordination layer gets a portal view (V1)

Status: rulings accepted 2026-12-26 PT (R155); building. Owner `member.derald`; steward
`member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm`.
Lane AIF-213 (`coordination_portal_view`, project `project.ai_friendly`).
Claim `coordination/aif/AIF-213.claim`, run `CLAUDE-20261226-AIF213`.
Written 2026-12-26. ASCII (`--`, `->`).
Ruling sheet: `docs/maintenance/AIF_213_RULING_SHEET_V1_20261226.md`.

> **Owner ask (2026-12-26):** "organize and standardize and normalize using
> our own x64base system, match what you can", then "proofs: fold it in" and
> "both" (open the lane AND raise the rulings).

## 1. Decisions already made -- this lane invents no model

| Where | Decision |
| --- | --- |
| `include/portal/tracking_schema.hpp` (AIF-086 M1) | **TABLE = STATE, MARKDOWN = ARGUMENT.** "state that is authored drifts, state that is derived cannot" |
| AIF-086 M1 | Natural-key FKs (`MKEY`, `LKEY`, `RKEY`), not numeric ids, because these seed from authored CSV |
| DQ-a (AIF-208) | The queue's truth is a git file edited only by PR. GitHub Issues dependencies were the alternative, **refused because they live outside x64base** |
| DQ-d (AIF-208) | `ai_portal_tasks.yaml` and `SYSTASK` folded into the dev-queue seed and marked superseded |
| The portal gateway | Three tiers: **fragments** (authoritative) -> **flat registries** (reviewed) -> **views** (each with a publication posture) |

The last row is the model this lane extends.

**CORRECTED 2026-12-26, same day: the first draft said here that the model
"is not written down anywhere as a contract". It is, and has been since
AIF-132.** `docs/contracts/DOTTALK_PORTAL_FEED_CONTRACT_V1.md` (schema
`dottalk.portal.feed.v1`, steward `member.ai.codex`, registry
`labtalk/registries/portal_feeds.yaml`, validator
`labtalk/ai_portal/validate_portal_feeds.py`) already requires of every feed
a durable id, its source authorities, its producer, its outputs with a
retention class, an evidence state, a sensitivity, lineage, named consumers
with a visibility, and a freshness policy -- and it carries the rule that
sensitivity flows only toward equal or more restricted consumers. Per-report
sensitivity is recorded in `labtalk/registries/portal.yaml`
(`portal.reports`), read by `build_reports.py` (`_report_sensitivity`), and
the publish boundary is argued in
`docs/reports/REPORTS_PUBLICATION_NOTE_V1.md`.

The draft's author searched for the word it had just coined ("surface",
"three-tier") and not for the house's word ("feed", "consumer"). A concept
search under your own vocabulary finds nothing and reads as absence -- the
portal-walk rule in `CLAUDE.md`, missed on the lane written to extend the
portal. What was "a contract to write" is a contract to CONFORM to.

**What the contract does not yet say, measured:** the word "fragment" occurs
zero times in the contract, zero in `portal_feeds.yaml`, zero in the
publication note. The fragments -> reviewed-registry reconciliation that
`/AI/health` reports (`pending_count`, `changed_ids`, `index_drift`) is
implemented and unwritten. That is the whole of the unwritten part.

**And no feed names a coordination source:** `portal_feeds.yaml` has no
record citing `DEV_QUEUE.csv`, `passes.csv`, the `SYSQ*` ledger, hand-offs
or claims. The gap in section 3 is therefore a gap in the feed registry
first and in the views second.

## 2. Measured 2026-12-26 on the LIVE gateway (`:3000/AI/`), not the published snapshot

**The measurement trap this lane was nearly built on.** A first pass read
`localhost:3002/AI/AI_PORTAL_REPORT.html` and reported the portal as three
weeks stale. That file is the PUBLISHED STATIC ARTIFACT -- four byte-identical
copies under `out/`, `public/`, `dist/` and `.gh-pages-deploy/`, all stamped
2026-12-19 06:47. `start-ai.ps1` states the split in words: the gateway on
:3000 owns `/AI/*` and serves "live reports, rebuilt per request"; :3002 is the
website. The portal's own index says it too -- "Do not conflate the consumers".
The owner caught it. **A consumer that LOOKS like the live one and answers from
a build is the AIF-118 shape**: nothing errors, the page renders, and the only
tell is the timestamp nobody reads.

`/AI/health`, 2026-12-26T17:16:25Z:

| Registry | fragment dir | live | snapshot | pending | index_drift | status |
| --- | --- | --- | --- | --- | --- | --- |
| `ai_runs.yaml` | `runs.d` | 51 | 51 | 0 | false | current |
| `proofs.yaml` | `proofs.d` | 125 | 125 | 0 | false | current |
| `lessons.yaml` | `lessons.d` | 28 | 28 | 0 | false | current |

`pending_total: 0`. Rebuilt every 300 s; last build 3.9 s. **Nothing is
drifting.** The live-vs-reviewed delta is measured and published per registry
(`pending_count`, `new_ids`, `changed_ids`, `flat_only_ids`, `index_drift`),
which is the part of this model worth copying rather than replacing.

Live counters: 7 boards, 1,408 posts, 36 members, 28 lanes, 18 open rulings
(13 ratified), 8 open items due of 52, 105 R-numbers cited with no register row.

## 3. The gap -- one coherent set, and it is the December build

Eight views exist. None covers:

| Not in the portal | Live size, 2026-12-26 | Tooling that exists | Lane |
| --- | --- | --- | --- |
| Dev queue (`SYSQITEM`) | 313 items: 221 done, 45 open, 29 parked, 18 doing; 17 `NEEDS_RULING` | `tools/git/dev_queue.py`, `.\Dev-Queue.ps1`, `PASS.DEVQUEUE` | AIF-208 |
| PR queue | the owner's assigned-PR backlog | `tools/git/pr_queue.py`, `.\PR-Queue.ps1`, `PASS.PRQUEUE` | AIF-082 |
| Passes | 34 rows, **27 active, 7 `proposed` with `ENTRY (new)`** | `tools/passes/upkeep_audit.py`, `passes.csv` | AIF-193 |
| Unacked hand-offs | 41 total, **13 OPEN, oldest 377 h** | `tools/bbs/handoff_status.py`; `PASS.HANDOFFS` is **proposed, unbuilt** | AIF-057 |
| Claims | 143 claim files, 1 with no intake row (AIF-192) | `PASS.CLAIMS` | AIF-050 |

**The portal predates the coordination build and never grew a view for it.**
That is the whole finding. The registers are already normalized -- by a better
model than a fresh design would have produced -- and what is missing is a
surface, not a schema.

**Corollary already visible in the table:** `passes.csv` has a `STATUS` column
with 7 `proposed` rows and **nothing ages them**. `PASS.HANDOFFS` sat
`proposed` while hand-offs aged to 377 hours. The catalog of gates is the one
register with no gate on it. This tree prices an ungated obligation at 33
percent compliance against 83-94 for a gated one (OI-037).

## 4. The proofs fold-in (owner: "proofs: fold it in")

Two small items, same lane because they are the same shape -- a declared
vocabulary and a restatement of it that has fallen behind.

**(a) One undeclared state in live data.** `proofs.yaml` declares 11
`proof_states` inline, each with a meaning -- which is the model form for an
enum in this tree. It uses 6. Exactly one value in use is not declared:
`recorded`, on **one** proof. Six declared states are unused (`idea`,
`help_documented`, `runtime_lab_candidate`, `student_ready`, `simulated`,
`historical_review_needed`). So this is a well-governed enum with a single
defect, not a mess.

| state | rows |
| --- | --- |
| `runtime_observed` | 75 |
| `source_defined` | 41 |
| `design_intended` | 4 |
| `validated` | 3 |
| `case_registered` | 1 |
| **`recorded` (undeclared)** | **1** |

**(b) A header restating a registry, seven values behind.**
`include/portal/tracking_schema.hpp` says of `SYSPROOF`:

    // STATE: runtime_observed / source_defined / validated / design_intended.

Four values. The registry declares eleven. **This is R150's shape inverted** --
R150 ruled that a document restating a header is a second source of truth that
decays toward contradiction; here a header restates a REGISTRY and has decayed
the same way. The fix is the same: point at the authority instead of copying it.

## 5. Steps (one PR each, each with a Windows check)

| Step | What | Depends on |
| --- | --- | --- |
| A | **Close the proofs enum.** Ruling sheet 213.2 and 213.3: either declare `recorded` or retag the one proof, and replace the header's four-value list with a pointer to `proofs.yaml`. No new schema | sheet 213.2, 213.3 |
| B | **`PASS.HANDOFFS`** -- build the `(new)` entry the catalog already registers, and add a gate that ages a `proposed` pass row | -- |
| C | **Register the coordination feeds** in `portal_feeds.yaml` under the EXISTING feed contract (dev queue, PR queue, passes, hand-offs, claims), each with authority, producer, evidence, sensitivity, consumers and freshness; `validate_portal_feeds.py` is the check. No new contract. The one unwritten part -- the fragment -> reviewed reconciliation -- goes to the contract's steward (`member.ai.codex`) as a proposed amendment by hand-off, not as an edit from this lane | sheet 213.4, 213.6 |
| D | **The coordination view**: dev queue, PR queue, passes, unacked hand-offs, claims, reading the feeds registered in C, with its sensitivity recorded in `portal.yaml` like every other report | C |
| E | **Join `SYSQITEM.LANE -> SYSLANE.LKEY`**, so lanes show their work items and items show their lane | D, sheet 213.1 |

**Corrected 2026-12-26 PT:** this section said D and E wait for Q4 of AIF-208 (the
PR queue moving onto `SYSQ*`). Q4 was already done: PR 327 merged 2026-12-16 PT.
The step table in `COORDINATION_DEV_QUEUE_V1.md` still said "PR open", which is
where the wrong reading came from; it is corrected too.

**213.1, built 2026-12-26 PT:** `dev_queue.lane_status` is the rule and
`tools/tracking/seed_tracking.py` uses it when it writes `SYSLANE`. A blocked item
makes the lane partial, every item done makes it landed, and a lane with no items
keeps the status read from its intake row. "Closed" and "retired" have no item
equivalent, so the row's word stands once no item is live. The live table changes
at the next reseed (`tools/tracking/reload_tracking_tables.dts`).

## 6. Not claimed

(Steps C and D, built 2026-12-26 PT: `feed.coordination.*` in `portal_feeds.yaml`, and
`tools/reports/coordination_view.py` at http://localhost:3000/AI/coordination. Step E is
open. The rest of this section is as first written.)

No view is built. No schema is changed. The `SYSTASK`-is-superseded reading
from the first pass is **withdrawn pending re-measurement on the live view** --
it was read off the 2026-12-19 artifact, and `/AI/`'s maintenance console still
lists tasks as a live CRUD entity, so the DQ-d supersession may be partial or
may not have reached the console. Nothing here sizes the work. The publication
posture of a coordination view is an owner call (sheet 213.4), not a default.

No R-number is cited by this document, deliberately. The register's rule is
to record a number before citing it, so the proposals live on the ruling
sheet until they are ruled; stamping one on an unruled proposal would make
the register say a decision exists.

**And the first draft broke that rule in the sentence that stated it** --
it named the next free number while explaining it was not naming one, and
the citation scanner counts a token wherever it appears. The daily advisory
moved from 105 cited-with-no-row to 106 the same hour. Corrected here; the
instance is kept because it is the cheapest possible demonstration that
`next_r.py`'s own instruction ("record it in the register BEFORE you cite
it") has no gate behind it, and because it is the shape
`proof.evidence.inference_dressed_as_measurement` names -- a correct
measurement, read out loud, becoming the defect it was describing.
