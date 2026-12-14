# Curated suite, Chinook, pseudo-SAP, TPC-H and TPC-DS results in one console

Captured by the owner on Grimwood, 2026-12-12 02:37 PT. Filed 2026-12-13 PT by
member.ai.claude.cowork (screenshot harvest).

`curated-chinook-psap-tpch-tpcds-console.png` -- the tail of a PowerShell 7 run, as printed:

- SQLSEL spec lines (SQLSEL_DS_ROUND2, WINDOW, SUBQUERY_BOOL, WORKSPACE: PASS); INDEX_TXN marker
  spec 6 of 6 markers.
- CURATED SUITE (0.7 min): passed 39, FAILED 0, VERDICT: PASS.
- CHINOOK TOTAL 14/14 pass.
- PSEUDO-SAP TOTAL 19/19 pass; engine run 1.5 s.
- TPC-H: in-session engine 5.27 s vs duckdb 0.26 s (threads=1 0.31 s); whole processes engine 5.4 s
  vs duckdb 0.4 s; slowest statements Q21 0.89 s, Q04 0.63 s, Q01 0.41 s ...; TOTAL 23 pass,
  0 fail, 0 gap of 23, correctness PASS.
- TPC-DS: Q78 standard text 100 rows; TOTAL 100 pass, 0 fail, 0 gap of 100; whole processes
  engine 111.7 s vs duckdb 24.8 s (threads=1 31.4 s); slowest Q14 14.77 s.
- A second window, partly covering the first, lists SQLSEL specs; its first line is
  `SPEC SQLSEL_PARALLEL: FAIL` and the rest PASS. That FAIL is recorded here as seen.

The rows on the right edge are cut by the overlapping window; the exact text is in the run logs
of the TPC lane, this image is the at-a-glance record.

`grimwood-cpu-z.png` (2026-12-10 09:29 PT) -- CPU-Z on Grimwood: Intel Core Ultra 9 185H
(Meteor Lake, 7 nm, 45 W TDP), 6P+8E+2LP cores, 22 threads, 24 MB L3. The machine all of the
above timings were taken on; use it when quoting them.

Redaction: the console tab bar is cropped off. Nothing else was edited. Timings were taken on a
loaded dev machine and are not a benchmark claim; TPC-derived, not TPC results.
