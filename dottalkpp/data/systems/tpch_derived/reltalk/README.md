# TPC-H-derived queries through RelTalk (REL), not SQLSEL

Status: review-needed. Started 2026-12-15 PT by member.ai.claude, on Derald's ask "could we simulate the
SF1 run over x64base with RelTalk instead of SQLSEL?" (proposal RELTALK_TPCH_PROPOSAL_V1, option A).

Numbers here are **TPC-H-derived**, not TPC-H results (see `../README.md` for credit and terms).

## What this is

22 DotScript ports (`queries/q01.dts` .. `q22.dts`) of the TPC-H-derived queries, where:

- every join goes through RelTalk: `REL ADD parent child ON f[,g] TO pf[,cf]`, walked by `TUPEXPORT`
  (the tuple graph over the relation tree) or `REL ENUM`. SQLSEL is never used;
- filters are the `TUPEXPORT ... FOR` clause (it sees only exported columns; dates as "YYYYMMDD");
- grouping, aggregates and ordering use native verbs: `AUTODBF`, `FIELDMGR APPEND`, `SORT`, `SCAN`,
  `VAR`, `IF`, `REPLACE`;
- each port prints its answer as `ROW|v1|v2|...` lines.

Some ports carry `* VARIANT v1 PORT old => new` / `* VARIANT v1 SQL old => new` lines: the same
parameter change on both sides, for queries whose standard parameters return no rows at a tiny scale
factor (Q02, Q05, Q07, Q11, Q18, Q20, Q21). `--variants` runs them too.

## Run

Cloud or WSL (any dottalkpp build, from the clone root):

    DOTTALK_INDEX_TRACE=0 python3 -I dottalkpp/data/systems/tpch_derived/reltalk/scripts/run_reltalk.py \
        --sf 0.001 --engine "$PWD/<path to dottalkpp>" --duckdb <duckdb CLI> --variants

Grimwood (tag engine dottalkpp\cmp_tag_engine, generates + builds SF0.001 if missing, then the SF1 hop
probe):

    pwsh -NoProfile -File D:\code\ccode\dottalkpp\data\systems\tpch_derived\reltalk\scripts\run_reltalk_grimwood.ps1

The scale factor's tables must exist (`../scripts/tpch_bundle.py gen` + `build.dts`). Output, all kept:

- `../sf<X>/reltalk_proofs/reltalk_report.txt`: PASS/FAIL per query, process time split into
  "RelTalk walks" (TUPEXPORT / REL ENUM lines) and "other passes";
- `../sf<X>/reltalk_proofs/reltalk_timings.csv`, `run_*.dts`, `transcript_*.txt`;
- `../sf<X>/reltalk_scratch/`: the scratch tables and CSVs each port builds (kept for reruns).

A RelTalk "scan limit" message makes a query FAIL (the answer would be short).

`scripts/probe_sf1_hops.dts` times single hops on the SF1 tables (read-only): one sequential lineitem
pass, `REL ENUM` order -> lineitem and customer -> orders, and first-match lookups lineitem -> orders
(early, middle, late key) and partsupp -> part.

## Why RelTalk is slow on joins (the finding)

A relation hop scans the child from the top until the key matches (`goto_first_match` /
`enum_chain_dfs` in `src/cli/set_relations.cpp`); it does not seek an index, even when the child has
one on the key. VFP's SET RELATION seeks the child's controlling index. So a join of N parent rows to a
child of M rows costs about N x M/2 row reads, and both grow with the scale factor. Results and
projections: `results/TPCH_DERIVED_RELTALK_2026-12-15.md` in the bundle.
