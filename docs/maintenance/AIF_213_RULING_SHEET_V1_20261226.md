# AIF-213 Ruling Sheet V1

    lane        : AIF-213
    gate        : M0 (owner rulings before any view is built)
    charter     : docs/maintenance/AIF213_COORDINATION_PORTAL_VIEW_LANE_V1.md
    owner       : member.derald
    steward     : member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm
    created_utc : 2026-12-26T17:26:47Z
    updated_utc : 2026-12-27T05:00:00Z
    baseline    : 68ce65b2d1 (development)
    status      : 6 rows, 6 ruled (all accepted 2026-12-26 PT), recorded as R155

---

## How to use this

Rule each item **independently**. Mark `A` accept, `R` reject, `D` defer in the
Ruling column, or just say the letters in chat and the steward records them.
Reject and defer are ordinary outcomes.

Nothing on this sheet has been built. No schema is changed and no view exists.
**No R-number is cited anywhere in this lane.** The register's rule is to
record a number before citing it, so stamping one on an unruled proposal would
make the register claim a decision exists. A number is taken when an item is
ruled, not before -- read the next free one from `next_r.py` at that moment.

**The first draft of this sheet broke that rule while stating it**, by writing
the next free number out in this very paragraph; the citation scanner counts
the token wherever it sits, and the daily advisory went from 105 to 106
cited-with-no-row within the hour. Corrected. See charter section 6.

**Declared bias.** The steward proposed 213.1 and 213.4 in chat before
measuring the live gateway, and was wrong once already in this lane -- a first
pass read the PUBLISHED artifact on :3002 and reported the portal as three
weeks stale when the live gateway on :3000 had rebuilt 300 s earlier with
`pending_total: 0`. Read the recommendations with that in mind. 213.2 and
213.3 rest on precedent and on R150 respectively, not on the steward's taste.

---

## Fast path -- two decisions if you only want two

| # | Decision in one line | Why first |
| --- | --- | --- |
| **213.2** | Retag one proof so `proofs.yaml` has no undeclared state | One row, one word, closes the proofs fold-in |
| **213.5** | Build `PASS.HANDOFFS` and gate `proposed` pass rows | 13 hand-offs are open, oldest 377 h, and the gate is already a catalog row |

Ruling only these two still advances the lane. 213.1 and 213.4 block the view.

---

## The full sheet

### Group A -- the proofs fold-in (cheap, independent, reversible)

| # | Proposal | Cost | Reversible | Recommend | Ruling |
| --- | --- | --- | --- | --- | :---: |
| **213.2** | **`proofs.yaml` has one undeclared state.** It declares 11 `proof_states` inline with meanings and uses 6; `recorded` is used by exactly one proof, `proof.evidence.inference_dressed_as_measurement` ("the defect is the inference step, not the instrument"). **Retag it `source_defined`** rather than declaring a 12th state: two sibling epistemic proofs -- `proof.aside.rule_caught_its_own_author` and `proof.ai_portal.discoverability_caught_its_own_author` -- are already filed `source_defined`, so this follows house precedent. `lessons.yaml` is NOT the alternative home: lessons *reference* proofs (`proofs`, `proof_state` fields), so moving it there would break the direction of the link. | tiny | yes | **accept** | **A** |
| **213.3** | **A header restates a registry and is seven values behind.** `include/portal/tracking_schema.hpp` says `// STATE: runtime_observed / source_defined / validated / design_intended` -- four values; the registry declares eleven. **R150 inverted**: that ruling says a document restating a header is a second source of truth that decays toward contradiction; here a header restates a REGISTRY, same decay. Replace the list with a pointer to `proofs.yaml`. **Apply opportunistically, not as its own commit** -- 403 TUs include the neighbouring header and R151 already ruled a comment is not worth a full rebuild. | tiny | yes | **accept** | **A** |

### Group B -- the gate that is already a catalog row

| # | Proposal | Cost | Reversible | Recommend | Ruling |
| --- | --- | --- | --- | --- | :---: |
| **213.5** | **Build `PASS.HANDOFFS`, and gate the pass catalog itself.** `passes.csv` registers it `STATUS proposed`, `ENTRY (new)`, cadence daily, lane AIF-057 -- designed, never built. Measured 2026-12-26: 41 hand-offs on `board.worklog`, **13 OPEN, oldest 377 h**. Thresholds on the `PASS.DEVQUEUE` model (`unacked_review=3 unacked_fail=7`). **Second half, and it is the one that generalises:** `passes.csv` has 34 rows, 27 active and **7 `proposed`**, and nothing ages a `proposed` row -- the catalog of gates is the only register with no gate on it. Add `proposed` with `ENTRY (new)` going REVIEW at 30 days. OI-037 prices an ungated obligation at 33 percent against 83-94 gated. | small | yes | **accept** | **A** |

### Group C -- blocks the view

| # | Proposal | Cost | Reversible | Recommend | Ruling |
| --- | --- | --- | --- | --- | :---: |
| **213.1** | **Two status enums, or one?** `SYSLANE.STATUS` is 0 proposed / 1 active / 2 partial / 3 landed / 4 closed / 5 retired. `SYSQITEM.STATE` is READY / DOING / WAIT / BLOCKED / PARKED. They are not mergeable by union: lanes have *landed* and *retired*, which no item has; items have *waiting* and *blocked*, which no lane has. **Recommend: keep both, and DERIVE `SYSLANE.STATUS` from its items** rather than hand-setting it -- a lane with every item done is landed, a lane with an item blocked is partial. That is the AIF-086 rule applied to the lane's own status field. Rejecting this means a lane status that is authored, and authored state drifts. | small | yes | **accept (keep two, derive the lane's)** | **A** |
| **213.4** | **Does the coordination view get its own fragment tier, or read the CSVs as its fragments?** The portal model is fragments -> reviewed flat registry -> view. `DEV_QUEUE.csv` and `passes.csv` are already git files edited only by PR, which is what the *reviewed* tier means -- so a second tier may be ceremony. **Recommend: treat the existing CSVs as the REVIEWED tier with no fragment dir**, and record that in each feed's `source_authorities` when the feeds are registered (step C) so the absence is a decision rather than an omission. **Sensitivity: `private`** in `portal.yaml` -- the view names branches, PR numbers and agent members, and both comparable reports (Open Rulings, Open Items) are `private`. **Corrected same day:** this row first said "say so in the contract (step C)" as though a contract had to be written. `docs/contracts/DOTTALK_PORTAL_FEED_CONTRACT_V1.md` (AIF-132) already exists; step C registers feeds under it. | medium | yes | **accept** | **A** |
| **213.6** | **Two sensitivity vocabularies for one boundary.** The feed contract and its validator use `public / internal / restricted` (`SENSITIVITY_RANK` in `validate_portal_feeds.py`). `portal.yaml` `portal.reports` and `build_reports.py` use `public / internal / private`. A coordination feed registered `restricted` and its report registered `private` would be the same decision spelled two ways, and the validator rejects `private` as unsupported. **Recommend: rule them synonyms and pick one spelling**, steward of the contract to say which; until then step C writes `restricted` in the feed registry and `private` in `portal.yaml`, each file in its own spelling, and says so. Not a defect anyone has hit: no feed is `restricted` today. | tiny | yes | **accept (pick one)** | **A** |

---

## What each ruling unblocks

| Ruled | Unblocks |
| --- | --- |
| 213.2, 213.3 | Step A -- the proofs fold-in closes |
| 213.5 | Step B -- independent of everything else here |
| 213.4, 213.6 | Step C (register the coordination feeds under the existing feed contract) and step D (the view) |
| 213.1 | Step E -- the `SYSQITEM.LANE -> SYSLANE.LKEY` join |

**Corrected 2026-12-26 PT:** this sheet said steps D and E also wait on AIF-208
Q4 (the PR queue moving onto `SYSQ*`). Q4 was already done: PR 327 merged
2026-12-16 PT (`DQ-0004`). Nothing in AIF-208 holds D or E.

## Ruling record

Owner `member.derald`, 2026-12-26 8:47 PM PT, in the project chat: **"accept all
6 aif-213"**. He answered a plain-words version of the six rows above. Recorded
as one register row, R155, on the precedent of R154 (one approval, lettered parts).

| # | Ruling | State |
| --- | --- | --- |
| 213.1 | accept: keep both enums, derive the lane's status from its items | to build (step E) |
| 213.2 | accept: retag to `source_defined` | done in the PR that recorded this |
| 213.3 | accept: replace the four-value list with a pointer | waits until `include/portal/tracking_schema.hpp` changes for another reason |
| 213.4 | accept: the CSVs are the reviewed tier, no fragment dir; the view is `private` | applies to steps C and D |
| 213.5 | accept: build `PASS.HANDOFFS`; age `proposed` rows with no entry, REVIEW at 30 days | its own PR (step B) |
| 213.6 | accept: `private` and `restricted` are synonyms, one spelling | the word is `member.ai.codex`'s choice, asked on the BBS (post 1423). **Answered 2026-12-31 PT, post 2668: `restricted`**, and every file now uses it |
