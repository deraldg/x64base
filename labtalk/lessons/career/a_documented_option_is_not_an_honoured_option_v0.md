# A Documented Option Is Not an Honoured Option v0

Status: draft
Audience: developer, maintainer, technical writer, ai_partner
Registry ID: `lesson.career.a_documented_option_is_not_an_honoured_option`
Lane doc: [LMDB mapsize override](../../../docs/maintenance/LMDB_MAPSIZE_OVERRIDE_LANE_V1.md) (AIF-065)
Observed: 2026-07-26 (run `COWORK-20260726-001`); settled and fixed 2026-07-27
Proof state: **runtime_observed** -- the effect, the cause and the fix are each measured
Proofs: `proof.lmdb.mapsize_override_on_attach`, `proof.lmdb.mapsize_override_replication_sysfunc`,
`proof.lmdb.mapsize_ladder_honoured_after_fix`

## Career Lesson

Its companion, `lesson.career.a_script_never_run_is_not_evidence`, says a claim
is evidence only when a transcript exists. That lesson is about artifacts nobody
executed.

This one is about artifacts that *are* executed, every day, successfully — and
still do not do what they say.

```text
a documented option is a claim about behaviour,
and claims need evidence like any other
```

Accepting a flag is not honouring it. Echoing it back is not honouring it.
Exiting 0 is not honouring it. An option is honoured only when something
**observably differs** between it set and unset — and until someone has measured
both, it is an unverified claim wearing the costume of a feature.

## The Case

This section and the next three describe the system as it was on 2026-07-26. The defect was
fixed the next day; see "How It Was Settled".

`BUILDLMDB` builds the LMDB index backend for a table. Its `@dottalk.usage`
contract documents a six-step size ladder and an explicit override:

```text
TINY 32M · SMALL 64M · MEDIUM 128M (default) · LARGE 256M · XL 512M · HUGE 1G
MAPSIZE <n>[K|M|G] YES          floor 8 MiB
```

Everything about that works. The presets parse. The floor is enforced. The
chosen value is formatted and printed back to the operator. The environment is
created at exactly that size. The documentation is accurate; the parser is
correct; the writer complies with both.

Then two other files undo it:

```cpp
src/xindex/cdx_backend.cpp:189   (void)mdb_env_set_mapsize(env_, 1024ull*1024ull*1024ull); // 1 GiB
src/xindex/lmdb_backend.cpp:80   (void)mdb_env_set_mapsize(env_, 1024ULL*1024ULL*1024ULL); // 1 GiB
```

`BUILDLMDB` is the **writer**. Those are the **attach** paths. The environment
grows to 1 GiB the first time its index is opened for use, regardless of what was
requested. `BUILDLMDB TINY` asks for 32 MiB, prints 32 MiB, produces 32 MiB — and
yields a 1 GiB file the moment anyone uses the index.

The entire ladder is cosmetic, and has been since it was written.

## Why It Stayed Invisible

Every piece is correct **in isolation**:

| Read this alone | Conclusion |
| --- | --- |
| the usage contract | a size ladder exists |
| `cmd_buildlmdb.cpp` | it is parsed, floored, applied, reported |
| the reload transcript | `mapsize 134,217,728 bytes (128 MiB)` — confirmed |
| `cdx_backend.cpp` | opens an env with a sensible 1 GiB map |

Nothing is stale. Nothing is a typo. No test fails. No error is printed. Every
file is defensible on its own terms, and reading any one of them leaves the
impression of a working feature.

The defect lives only in the **relationship between two paths over one artifact**
— the same shape as `DOTSCRIPT_COMMENT_PREFIX_EXECUTION_PATH_DRIFT_V1`, where
`DOTSCRIPT <file>` and `--script <file>` disagreed about comment prefixes and both
returned exit code 0. Single-file review cannot see either. That is a structural
limit of reading, not a lapse of attention.

## How It Was Actually Found

A disk filled during an unrelated catalog reload.

Not an audit. Not a test. Not review. The system ran out of room mid-backup, and
the investigation into *why* walked back through the index tree.

The confirming check took one command — `stat` every `data.mdb`, count distinct
sizes — and named both offending constants before either file was opened:

```text
71 live files at   134,217,728 bytes   (128 MiB)
41 live files at 1,073,741,824 bytes   (  1 GiB)
 0 files at anything else
```

Two values. Two constants in the source. Nothing in between.

**Bimodality in a measurement that ought to be continuous is a signature of two
writers disagreeing.** Index sizes should vary with row count, key width and
fill. Finding exactly two distinct values across 112 environments meant nothing
was choosing a size based on data — two hardcoded numbers were fighting, and the
distribution said which files to open.

That is a transferable move. When a measurement clusters where it should spread,
stop reading and start counting.

## The Cost

- ~8× storage inflation wherever an index has ever been attached
- a 99 GB `lmdb\` tree; ~50 GB of it superseded archives, each 8× oversized
- a benchmark axis that cannot be used at all: a 30,124-row table and a 9-row
  table both occupy 1,073,741,824 bytes, so any x64base-vs-SQLite storage
  comparison would measure attach history rather than the database

The third is the expensive one. A storage number published from this tree would
have been wrong, defensible-looking, and very hard to retract.

## How It Was Settled

On 2026-07-26 the **effect** was measured and the **cause** was only argued, from two
constants in the source and two sizes on disk that matched them. By the companion
lesson's rule that is not a transcript, so this document stayed at `source_defined`
and named the experiment that would decide it: build small, attach an index, measure
the file again.

The next day it was run, on three tables:

| Table | Rows | Program | Before attach | After attach |
| --- | --- | --- | --- | --- |
| SYSSUBCMD | 31 | before the fix | 134,217,728 | 1,073,741,824 |
| SYSFUNC | 69 | before the fix | 134,217,728 | 1,073,741,824 |
| SYSARGS | 249 | before the fix | 33,554,432 | 1,073,741,824 |
| SYSARGS | 249 | after the fix | 33,554,432 | 33,554,432 |

The last two rows are the strongest evidence: same table, same commands, and only the
program differs. The size no longer changes, so `TINY`, the preset tested after the fix,
is honoured.

Three things the experiment taught that the argument had not:

- **The trigger was not the one predicted.** The file grew at `USE`, when the index was
  attached automatically, and not at `SET ORDER` or `SEEK`.
- **Two earlier tries showed no change, for reasons that had nothing to do with the
  question.** One run stopped early on a bad path; the other could not find the index.
  A test that never ran and a test that found nothing look the same from outside, so
  the procedure now names the lines a transcript must contain before its numbers count.
- **The obvious fix was wrong.** Deleting the two calls would have left LMDB's own
  default of 10 MiB. Passing zero, `mdb_env_set_mapsize(env_, 0)`, tells LMDB to keep
  the size already stored in the file.

## The Gap It Exposes in Our Own Tooling

`stack_audit_v1` compares documentation against tables. The census compares
source against contracts. **Neither compares a documented option against its
observable effect.**

Which means every option in every `@dottalk.usage` block in the repository is
currently an unverified claim. Most are probably fine. `BUILDLMDB`'s size ladder
was probably fine too, right up until someone measured it.

A finding class for this — pick an option, state what must observably differ, run
both — would be the natural next guard.

## Next Gate

A reader who did not write this lesson follows it, then owner review. The check described
above, which would test each documented option against its effect, is a separate piece of work.
