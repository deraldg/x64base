# House Theses -- Registry

> **Curated copy, 2026-12-24.** Add new entries here. The first version stays, frozen, at
> `src/AIPortal/sessions/2026-07-21_claude_recno64_indextxn_onboarding/THESES_REGISTRY_V1_20260721.md`.
> Only punctuation was changed in the move (ASCII house style). File names given without a
> path are in that session folder. The proof counts, the ledger links, T2's "See also" and T3
> are new.

## What a "thesis" means here

A **thesis** is an empirical, **falsifiable** house claim about how DotTalk++ is built or
how it behaves -- not a preference or a style rule. Because it makes a prediction, it earns
its place by accumulating **proofs** and would be retired if the evidence stopped coming.

Every thesis in this registry carries:
- a one-line **statement**,
- a **falsification clause** (what would weaken/kill it -- kept honest on purpose),
- a **proof-ledger** whose entries pass three tests -- **coupling | yield | co-development**
  -- and are graded **Strong / Moderate / Weak** (see the co-development ledger for the
  worked standard).

## Registry

| ID | Thesis | Statement (short) | Proof-ledger | Proofs |
|----|--------|-------------------|--------------|--------|
| **T1** | Co-Development | New work proves the engine; testing and documentation co-develop with the code, not after it (build the pieces together). | `CO_DEVELOPMENT_THESIS_LEDGER_V1.md` | 6 on 2026-08-12: 5 Strong, 1 Moderate |
| **T2** | Co-Planning | Top-down design and bottom-up foundation are planned from both ends to meet in the middle, like a bridge (plan the directions to converge). | `CO_PLANNING_THESIS_LEDGER_V1.md` | 1 on 2026-07-21: 1 Strong |
| T3 | Computer Fundamentals (**not recorded yet**) | Known computer fundamentals solve modern problems: find and name the fundamental first, then build on it. | `COMPUTER_FUNDAMENTALS_THESIS_LEDGER_V0.md` | No Strong proof; 3 candidates, best Moderate (2026-12-24) |

## T1 -- Co-Development (recorded)

> New work *proves* the engine. Testing and documentation **co-develop** with the code --
> a feature build is also an audit of every surface it touches; defects below the test
> frontier are flushed out by reading/exercising those surfaces to build something new.

- **Falsification:** feature lanes whose "read the surfaces" pass yields nothing; defects
  that only ever come from dedicated QA and never from adjacent building; a ledger of only
  Weak proofs.
- **Proof-ledger:** `CO_DEVELOPMENT_THESIS_LEDGER_V1.md`. Its scoreboard is the current count.

## T2 -- Co-Planning (recorded)

> Top-down design and bottom-up foundation are planned and built **from both ends at once**,
> engineered to **meet in the middle** -- a bridge from both banks to a surveyed meeting
> point. The **top** (design) declares what the **bottom** (foundation/pieces) must carry;
> the bottom declares what the top can honestly promise; the shared plan makes them converge.

- **Distinct from T1:** T1 builds the *parts* of one artifact together (code+test+docs);
  T2 plans the two *directions* of the whole to converge (design <-> foundation). Siblings.
- **Falsification:** success by pure sequencing (foundation-fully-first, or design-fully-
  first) with no mid-planning; or spans that miss (design promises what the foundation can't
  deliver; foundation builds what no design needs).
- **Proof-ledger:** `CO_PLANNING_THESIS_LEDGER_V1.md` -- CP1: AIF-043 in-memory lane
  -- charter (top) + M1 assembly (bottom) co-planned to meet at the `io()` seam. Strong.
- **See also:** `docs/ai-friendly/ENTITY_LIFECYCLE_AND_THE_BRIDGE_V1.md`, the later doctrine on
  the same bridge. It uses "build up" for declared structure and "build down" for observed
  evidence, so do not map its up and down onto this entry's top and bottom.

## T3 -- Computer Fundamentals (wording approved, not recorded)

Drafted by Claude at Derald's request. Derald approved the statement as written on 2026-12-24.
**Not recorded yet:** by this registry's own rule a thesis is not real until it has its first Strong
proof. Its best proof was graded Strong at first, and Derald set it to Moderate the same day.

Derald's words, 2026-12-24 (spelling corrected):

> "I am using computer fundamentals to solve modern problems."

Statement (wording approved by Derald, 2026-12-24):

> A problem that looks new, such as several AI sessions sharing one repository, usually contains
> an old one that computing has already solved. **Find and name the fundamental first**, then
> build on it. Its known strengths and its known limits both carry over.

- **Distinct from T1 and T2:** T1 says the parts are built together. T2 says design and foundation
  are planned to meet. T3 says where the solution comes from.
- **Falsification:** modern problems here that no known fundamental fits; fundamentals that are
  only named after the work is done; or a known limit that never shows up in ours, which would
  mean the likeness is only in the name.
- **Proof-ledger:** `COMPUTER_FUNDAMENTALS_THESIS_LEDGER_V0.md`. Best so far, Moderate:
  a conch lease that nobody gave back ended by itself, and the next landing got its turn. Nobody was
  waiting in the queue at the time.

## How to add a thesis (template)

```
## T<n> -- <Name>
> <One-line statement of the claim.>
- Falsification: <what evidence would weaken or kill it>
- Proof criteria: coupling (building A required engaging B) | yield (real defect fixed /
  invariant hardened) | co-development (test + doc moved with the fix, same session)
- Proof-ledger: <THESIS_<NAME>_LEDGER_V...md>  (create alongside; grade each proof S/M/W)
```

Candidate T4+ seeds Derald may want to formalize (statements are his to write): the
**representative-by-design / Rule of Three** principle (referenced in AIF-037; Derald's
independent derivation dates to ALCOA **1990**, ~9 years before the Roberts/Fowler public
naming in *Refactoring*, 1999), the **"report-only, propose->review->promote"** authority-chain
discipline, or the **fixed-length typed-tuple as the single schema/typing carrier** invariant.
Listed only as prompts -- a thesis isn't real here until it has its statement, its
falsification clause, and its first Strong proof.
