# The 80/20 Rule and a Full Index Map v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.lmdb_map_growth_80_20

## Purpose

Teach three habits with one small, measured failure from the engine itself:

- **Warn at 80%.** A warning is only useful while there is still room to act.
  At 80% full there is a fifth of the space left; at 100% there is none.
- **Grow by doubling.** When space runs out, double it. Rare, large steps cost
  less in total than many small ones.
- **Know who owns a resource.** The crash this lesson came from was one freed
  object freed a second time.

It is also the owner's working rule, the 80/20 rule: a small share of the
causes produces most of the effect, so find that share first.

## Credits

- **Vilfredo Pareto** (economist, 1848-1923) observed in the 1890s that about
  80% of the land in Italy was owned by about 20% of the people.
- **Joseph M. Juran** (quality engineer, 1904-2008) generalised it as "the
  vital few and the trivial many" and named it the Pareto principle.
- **LMDB** (Lightning Memory-Mapped Database, Howard Chu / Symas Corporation,
  OpenLDAP Public License) is the key-value store under DotTalk++ CDX tags.

The 80% warning line is a capacity rule of thumb in the same spirit, not a
law Pareto proved: leave the last fifth for the surprises.

## Background: what "the map is full" means

An LMDB environment is one file mapped into memory. Its size, the **map size**,
is fixed when the environment is opened. BUILDLMDB picks it from the row count.
Every APPEND, IMPORT, REPLACE or COMMIT on a table with an attached tag adds or
moves keys in that file, so a table that keeps growing eventually fills it.

Before 2026-12-15 a full map was not handled on that write path. LMDB returned
`MDB_MAP_FULL`; the engine then called `mdb_txn_abort` on a transaction that
`mdb_txn_commit` had already freed. On Linux that is a segmentation fault: the
program crashed instead of saying "the index is full". (OI-076, fixed in PR 245.)

## Campus Path

```text
concept.capacity.headroom / concept.growth.doubling / concept.resource.ownership
-> app.dottalkpp.runtime
-> dataset.synthetic.lmg (generated: 40,200 blank C(240) keys)
-> CREATE / CDX ADDTAG / BUILDLMDB MAPSIZE / APPEND MANY / SEEK
-> proof.regression.lmdb_map_growth
-> lesson.student.lmdb_map_growth_80_20
```

## Setup

Run the regression and read its transcript:

```text
REGRESSION RUN LMDB_MAP_GROWTH
```

Then open `dottalkpp/data/scripts/lmdb_map_growth_regression.dts` beside it.
The script builds table LMG with one C(240) tag, makes the index map 8 MiB on
purpose (`BUILDLMDB CLEAN MAPSIZE 8M YES`), and appends rows until it fills.

## Student Path

1. Estimate before you run. Each key is 240 bytes plus an 8-byte record
   number, and LMDB adds a few bytes per entry and leaves pages part-empty.
   About how many rows fit in 8 MiB?
2. Run it. Find the line `LMDB: index map 80% used (...)`. How many rows had
   been appended when it appeared?
3. Find `LMDB: index map full during index write (...); grown 8 MiB -> 16 MiB.`
   Did any row fail? (Marker `LMG_T1_every_row_landed` answers.)
4. Find the reopen arm. Why does the second session see 16 MiB without being
   told? (LMDB stores the map size in the file; opening with size 0 adopts it.)
5. Count the doublings it would take to go from 8 MiB to 1 GiB. Compare that
   with growing 8 MiB at a time.

## Expected Observations

Measured 2026-12-15 PT, cloud Linux (g++ 13.3, Release):

- The 80% warning prints **once**, during the APPEND of 24,000 rows, with the
  map at 7 MiB of 8 MiB. Nothing has failed yet.
- The map fills during the next APPEND. It doubles once, to 16 MiB, the write
  is retried, and all 40,200 rows are indexed.
- After CLOSE and a fresh USE, a REPLACE keeps the tag current and SEEK finds it.
- The engine before the fix crashed on the same script (exit 139).

## Why these choices

- **Why 80% and not 95%?** The warning has to arrive while a person can still
  act: plan a rebuild, free disk, choose a size. The writes between 80% and
  100% still succeed, so the warning costs nothing but one line.
- **Why once?** A warning that repeats on every write is noise, and noise gets
  ignored. After a growth the map is new, so it may warn once more.
- **Why double?** Growing by a fixed step pays the growth cost again and again.
  Doubling pays it rarely: to reach N bytes it grows about log2(N/start) times,
  and the total work stays proportional to N (the same reason `std::vector` and
  Python lists double).
- **Why a cap (64 GiB)?** A silent unlimited growth can fill a disk. Past the
  cap the engine refuses in words and points at `BUILDLMDB MAPSIZE`.

## Questions

1. Where else would an 80% warning help? (Disk, memory, a column width, a
   tablespace, a mailbox quota.)
2. Find the 20% of causes behind 80% of slow queries in the TPC-H-derived run.
   Which measurement tells you?
3. `mdb_txn_commit` frees its transaction even when it fails. Write the rule
   that would have prevented the crash, in one sentence.
4. On Windows the data file takes the full map size on disk. What does doubling
   cost there that it does not cost on Linux?

## Safety

The regression writes only its own table LMG in the SANDBOX paths and erases
it at both ends. On Windows the 16 MiB data.mdb lasts until LMG is erased.

## Proof Links

- Regression `LMDB_MAP_GROWTH` (`dottalkpp/data/scripts/lmdb_map_growth_regression.dts`,
  LmdbMapGrowthV1): one 80% warning before the growth, one growth 8 -> 16 MiB,
  five true markers.
- Code: `include/xindex/lmdb_map_growth.hpp` (grow, adopt, warn),
  `src/xindex/cdx_backend.cpp`, `src/xindex/lmdb_backend.cpp`.

## Next Gate

Run the regression on Grimwood (MSVC) and record the Windows numbers here; add a
reviewed worksheet with answers written by someone other than the author.
