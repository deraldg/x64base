# Computer Fundamentals Thesis (T3) -- Ledger

Status: **DRAFT** ledger, review-needed. Derald approved the thesis statement on 2026-12-24. The
thesis is not recorded until it has a Strong proof; see `THESES_REGISTRY_V1.md`.
The proof test, the grades and the entries below are proposals by Claude, 2026-12-24.

> **Thesis.** A problem that looks new, such as several AI sessions sharing one repository,
> usually contains an old one that computing has already solved. Find and name the fundamental
> first, then build on it. Its known strengths and its known limits both carry over.

## What counts as a proof (all three)

1. **Named first:** a design record names the fundamental, and where it comes from, before the
   code was written.
2. **Load-bearing:** the code really uses it. Take it out and the problem returns.
3. **Observed:** a saved run shows it solving the problem in its real setting.

**Strong** meets all three. **Moderate** meets two. **Weak** meets one, or is a likeness noticed
afterwards.

## Candidates

| # | Modern problem | Fundamental | Named first | Load-bearing | Observed | Grade |
| --- | --- | --- | --- | --- | --- | --- |
| CF1 | Several AI sessions want to land work in one repository | Lease: a lock that ends by itself (Gray and Cheriton, 1989) | Yes | Yes | On a test store only | Moderate |
| CF2 | Many pull requests wait, and some need others first | Dependency order (Kahn, 1962) | No | Yes | On stand-in data only | Weak |
| CF3 | A message to a learning system may get lost | Outbox, retry and a repeat-safe key | Not shown | Yes | With a stand-in receiver only | Weak |

**CF1, the conch.** `docs/maintenance/X64BASE_CONCH_LEASE_LOCK_SCOPING_V1.md` section 4 cites the
lease papers. Git shows the order: the design that cites them is commit `421baa3c3`, and the
first conch code is `c1216bcee`, about two hours later. Proof: `proof.queue.conch_lease`. The known limit carried over too: the lease is advisory, and git does
not check it.

**CF2, the queues.** Proof: `proof.queue.dependency_order`.
The first queue code, commit `dad235224`, already says "topological order" in a comment. The
credit to Kahn came later the same day, in `41836db04`, so no design named it first. Counter-evidence to keep: `proof.queue.pr_history_coverage`
found that the queue's own record had judged only 29 of 570 merges. Pull request 891, still open
on 2026-12-24, reports judging all 570 on a copy: 559 in order, 11 not. If it lands, grade the
"Observed" column again. The merge order was never compared with what happens without a queue.

**CF3, the LMS outbox.** Proof: `proof.queue.outbox_delivery`. Known limit seen: a lost answer
makes the retry deliver twice, so the receiver must recognize the repeat. No real learning system
was contacted. No design record that names the pattern before the code was found.

## What would raise the grades

- CF1: a saved record of two real sessions wanting the conch at once, with one of them waiting.
- CF2: evidence that the order prevented a bad merge. "Named first" cannot be repaired now, so
  Moderate is the most it can reach.
- CF3: one delivery to a sandbox learning system, with the answer lost on purpose.

## Scoreboard

No accepted proofs. Three candidates: 1 Moderate, 2 Weak (2026-12-24). T3 needs one Strong proof.
