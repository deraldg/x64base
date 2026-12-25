# Computer Fundamentals Thesis (T3) -- Ledger

Status: recorded, with one Strong proof. Derald approved the thesis statement on 2026-12-24. The proof
test, the grades and the entries below were written by Claude, and Derald accepted them by merging
the pull request that added the Strong grade; see `THESES_REGISTRY_V1.md`.

> **Thesis.** A problem that looks new, such as several AI sessions sharing one repository,
> usually contains an old one that computing has already solved. Find and name the fundamental
> first, then build on it. Its known strengths and its known limits both carry over.

## What counts as a proof (all three)

1. **Named first:** a design record names the fundamental, and where it comes from, before the
   code was written.
2. **Load-bearing:** the code really uses it. Take it out and the problem returns.
3. **Observed:** a saved run shows it solving the problem in its real setting.

For a lease, "observed" needs a real lease that ended by itself. Giving the conch back shows only that
the queue works, which any lock with a queue could do.

**Strong** meets all three. **Moderate** meets two. **Weak** meets one, or is a likeness noticed
afterwards.

## Proofs and candidates

| # | Modern problem | Fundamental | Named first | Load-bearing | Observed | Grade |
| --- | --- | --- | --- | --- | --- | --- |
| CF1 | Several AI sessions want to land work in one repository | Lease: a lock that ends by itself (Gray and Cheriton, 1989) | Yes | Yes | Yes, once: a real lease ended by itself | **Strong** |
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
- **What it does not show:** nobody was in the queue when the lease ran out, both programs used the
  same member name, and why the first one never gave the lease back is not known. It is also the
  only expiry on this repository in the log so far.
- **A real wait, seen separately:** on 2026-12-24 Codex held lease 795, a Claude sync queued with
  ticket 15, and it got lease 796 after Codex gave the conch back.
- **The extreme, staged:** `proof.queue.lease_extremes_staged`, set up on purpose on a throwaway
  store with the real conch server. The holder and the first program in line were both killed. The
  lease ran out, the dead waiter was skipped, and the two live programs got their turns in order.
  With the expiry rule removed, nobody got a turn. A staged run is support, not a second Strong
  proof, because "observed" asks for the real setting.
- **The known limits carried over too:** the lease is advisory, and git does not check it. The design
  said on 2026-12-11, before the code, that a holder which stalls past its expiry "can wake up and
  keep writing" (section 6.6). The staged run shows it. Paused before its last check, the old holder
  was stopped. Paused between the check and the commit, it committed during someone else's turn and
  broke that landing.
- **Found on the way:** the lease passes on the turn, not a clean work area. In a shared staging area,
  the old holder's staged file ended up in the next program's commit. The house script `New-LanePR`
  has a staged-files guard and a separate worktree for this; the staged run used neither.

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

- CF1 is Strong. It would be stronger with a natural case of a program from another member already
  waiting when a lease runs out. So far that exists only as a staged run.
- CF2: evidence that the order prevented a bad merge. "Named first" cannot be repaired now, so
  Moderate is the most it can reach.
- CF3: one delivery to a sandbox learning system, with the answer lost on purpose.

## Scoreboard

One Strong proof (CF1). Two candidates, both Weak (2026-12-24).
