# Computer Fundamentals Thesis (T3) -- Ledger

Status: **not recorded**, no Strong proof yet; see `THESES_REGISTRY_V1.md`. Derald approved the thesis
statement on 2026-12-24. The entries below were written by Claude. CF1 was graded Strong for a few
minutes that day (pull request 910); Derald then set it to Moderate: "go with moderate proof, and look
for another instance where there is another in the queue".

> **Thesis.** A problem that looks new, such as several AI sessions sharing one repository,
> usually contains an old one that computing has already solved. Find and name the fundamental
> first, then build on it. Its known strengths and its known limits both carry over.

## What counts as a proof (all three)

1. **Named first:** a design record names the fundamental, and where it comes from, before the
   code was written.
2. **Load-bearing:** the code really uses it. Take it out and the problem returns.
3. **Observed:** a saved run shows it solving the problem in its real setting.

For a lease, "observed" needs a real lease that ended by itself **while someone else was already in the
queue**, and that waiter getting the next turn. Giving the conch back shows only that the queue works,
which any lock with a queue could do. A run that was set up on purpose must say so.

**Strong** meets all three. **Moderate** meets two. **Weak** meets one, or is a likeness noticed
afterwards.

## Proofs and candidates

| # | Modern problem | Fundamental | Named first | Load-bearing | Observed | Grade |
| --- | --- | --- | --- | --- | --- | --- |
| CF1 | Several AI sessions want to land work in one repository | Lease: a lock that ends by itself (Gray and Cheriton, 1989) | Yes | Yes | Partly: a real lease ended by itself, with nobody in the queue | Moderate |
| CF2 | Many pull requests wait, and some need others first | Dependency order (Kahn, 1962) | No | Yes | On stand-in data only | Weak |
| CF3 | A message to a learning system may get lost | Outbox, retry and a repeat-safe key | Not shown | Yes | With a stand-in receiver only | Weak |

**CF1, the conch.** `docs/maintenance/X64BASE_CONCH_LEASE_LOCK_SCOPING_V1.md` section 4 cites the
lease papers. Git shows the order: the design that cites them is commit `421baa3c3`, and the
first conch code is `c1216bcee`, about two hours later. Proofs:
`proof.queue.conch_lease` (every rule, on a test store) and
`proof.queue.abandoned_lease_recovered` (the real event).

- **What happened:** on 2026-12-15 UTC a landing on Grimwood took lease 135, renewed it twice and
  never gave it back. 52 minutes after the last renewal another landing asked for the conch. Lease
  135 was marked expired and lease 136 was granted in the same second. Nobody had to break it.
- **Take it out and the problem returns:** the same requests were replayed at the same times. The
  shipped code grants the second one. With the expiry rule removed, it waits behind a holder that
  is gone, until the owner steps in.
- **Why it is not Strong:** nobody was in the queue when the lease ran out, both programs used the
  same member name, and why the first one never gave the lease back is not known. It is also the
  only expiry on this repository in the log so far.
- **A real wait, seen separately:** on 2026-12-24 Codex held lease 795, a Claude sync queued with
  ticket 15, and it got lease 796 after Codex gave the conch back.
- **The known limit carried over too:** the lease is advisory, and git does not check it.

**CF2, the queues.** Proof: `proof.queue.dependency_order`.
The first queue code, commit `dad235224`, already says "topological order" in a comment. The
credit to Kahn came later the same day, in `41836db04`, so no design named it first. Counter-evidence to keep: `proof.queue.pr_history_coverage`
found that the queue's own record had judged only 29 of 570 merges. The record now judges all 570
(`proof.queue.pr_history_judged`, and the owner's own run on Grimwood on 2026-12-24): 559 in order,
11 not. That measures the order, not whether the queue caused it, and merge order was never compared
with what happens without a queue. So the grade stays Weak.

**CF3, the LMS outbox.** Proof: `proof.queue.outbox_delivery`. Known limit seen: a lost answer
makes the retry deliver twice, so the receiver must recognize the repeat. No real learning system
was contacted. No design record that names the pattern before the code was found.

## What would raise the grades

- CF1: a real lease that runs out while another program is already in the queue, and that program
  getting the next turn. Best if the two use different members.
- CF2: evidence that the order prevented a bad merge. "Named first" cannot be repaired now, so
  Moderate is the most it can reach.
- CF3: one delivery to a sandbox learning system, with the answer lost on purpose.

## Scoreboard

No Strong proof. Three candidates: 1 Moderate, 2 Weak (2026-12-24). T3 needs one Strong proof.
