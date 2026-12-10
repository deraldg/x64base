# Pinocchio page: maturity milestones and slower-result lessons (DRAFT V1)

Status: DRAFT for Derald's review. Nothing here is on the site. Ticket: OI-079
(`coordination/OPEN_ITEMS.md`). Written 2026-12-09 PT by Claude (thread "Update
the Pinocchio section for maturity milestones"), from Derald's request of
2026-12-09 PT.

Target page: `content/docs/engine/pinocchio-benchmarks.mdx` in `D:\dev\x64base-site`
(branch `claude/project-thread-s6mew5`). Route `docs/engine/pinocchio-benchmarks`.

## 1. What the Pinocchio area is today (review, 2026-12-09 PT)

| Where | What it says now | Finding |
| --- | --- | --- |
| `content/docs/engine/pinocchio-benchmarks.mdx` (14.9 KB, 9 H2 sections) | Measurement record: July navigation baseline, record addressing past 2^31, scale-verb fixes, WAL durability slice, scan-evaluator baseline, AIF-168 performance lane (22x), machine identity, publication boundary, next gate | Never states the joke (x64base is not a "real" RDBMS, as Pinocchio was not a real boy). Has no maturity-milestone section. Banner says evidence current through 2026-09-22; nothing since (ODBC, KEY_FORMAT 3, byte-order work). |
| `app/docs/page.tsx:127`, `app/downloads/page.tsx:50` | "million-row navigation baseline / results" | Card text would need one more phrase if milestones land. |
| `app/page.tsx:112`, `config/sidebars.ts:37` | Link "Pinocchio benchmarks" | Fine. |
| `app/schemas/page.tsx:61` | Pinocchio = 2-table X64 DBF scale fixture | Fine. |
| `content/news/announcements/documentation-flush-pinocchio-progress.mdx` | July news item | Historical, static by ruling; leave it. |
| `content/docs/engine/rdbms.mdx` ("DBMS and RDBMS") | The serious answer to "is it relational" | The milestone section should link here instead of restating it. |
| Section matrix (ccode `tools/fullstack_docs/website_section_matrix_v1.csv`) | 10 rows for the page (page + 9 sections), all `dynamic / automatic`, class `reported` | `automatic` was the default for class `reported`, but no generator writes this page; AI threads append to it and Derald reviews. Changed to `dynamic / ai` with maintenance instructions (see section 4). |

## 2. Proposed new section A (insert after the opening paragraph, before "Current proof state")

```mdx
## Is it a real database yet?

Pinocchio wanted to be a real boy. x64base is often told it is not a "real"
RDBMS: it grew out of teaching code, from the xBase family, and it says where
it stops (see [DotTalk++ as a DBMS and an RDBMS](/docs/engine/rdbms)). This
section is the growth chart. Each row is a milestone that real database
systems are expected to pass, with the date it was proven and where the proof
lives. Rows are appended, never rewritten; a milestone that later regresses
gets a new row saying so.

| Date | Milestone | What it shows | Evidence |
| --- | --- | --- | --- |
| 2026-11-30 | Native NULL in x64 tables, through writes, COPY/SORT and index keys | Three-valued data is stored, not faked with blanks | AIF-169 P4 specs, engine `0c098c845` |
| 2026-12-03 to 2026-12-05 | ODBC driver: Microsoft Excel and Access read Cascade ERP (43 tables and views); Access and LibreOffice Base also write | Ordinary tools other people wrote can use x64base without knowing it is x64base | ODBC client matrix (`tools/odbc_inspect/capabilities/odbc_clients.csv`) |
| 2026-12-07 | SQL Server 2022 reads x64base through a linked server; all 43 Cascade counts match | A commercial RDBMS treats x64base as a data source | same matrix, row "SQL Server linked server" (Partial: sp_columns_ex returns no rows) |
| 2026-12-08 | ODBC driver 0.3.4 published in two flavors (plain and LMDB); DBeaver Enterprise lists all 60 sample tables with their indexes | A general database IDE browses x64base | tags `odbc-v0.3.4-nolmdb`, `odbc-v0.3.4-lmdb` |
| 2026-12-09 | LMDB index key format 3: equal keys kept in record order, host byte order stamped | The ordered key store has a defined, versioned on-disk format, and old formats are refused until rebuilt instead of read wrongly | engine `4d982f336`, `7b0817911` |
| 2026-12-09 | Byte-order work for mainframes started: DBF header, x64 header and x64 memo now go through one little-endian codec, checked against golden bytes of every on-disk format | The file formats no longer depend on the machine that wrote them; first target is Linux on IBM Z (big-endian). Not yet run on a mainframe. | AIF-186, engine `67440df62`, `257556e00`, `935e8e9ee`, `0acb707ca` |

The joke cuts both ways. A real RDBMS also publishes where it is slower than
the others; that is the next section.
```

## 3. Proposed new section B (insert after "Next benchmark gate", as the last section)

```mdx
## When x64base is slower: four questions

A slow or large result is not a failure. Correctness is pass or fail (a query
either returns the oracle's rows or it does not); timings and sizes are not.
Each slower result gets four answers, written here when it is published:

1. **Why is it slower?** The measured cause, or "not yet measured".
2. **Can it be fixed?** A defect with a known fix, and its ticket.
3. **Can it be improved?** Design changes that would help even without a defect.
4. **Why are the other databases better here?** What SQLite, PostgreSQL, LMDB
   or others do that x64base does not, said fairly.

### Bulk import: IMPORTSQL loads about 37 rows per second (2026-12-09)

Measured on the attested machine with the S/4-style ERP test bundle at scale
0.01: about 36,000 rows across 43 tables took 970 seconds.

1. *Why:* not yet measured. A read-only profile of the IMPORTSQL write path
   comes first. The rate is close to what the SQLite FAQ gives for one
   transaction per row ("a few dozen transactions per second"), so per-row
   commits are the first suspect, not a finding.
2. *Fix:* tracked as OI-077 (profile, then a fix plan before any engine edit).
3. *Improve:* batch rows per write, and build indexes once at the end instead
   of per row.
4. *Others:* the SQLite FAQ says SQLite "will easily do 50,000 or more INSERT
   statements per second on an average desktop computer" when they share a
   transaction; PostgreSQL's `COPY` is built for bulk loads.

### LMDB index size: 5.4 GB on disk for 6 MB of data (2026-12-09)

Same bundle. Each table's LMDB index environment was built at the fixed
128 MiB default map size, and on Windows the data file took that full size
on disk.

1. *Why:* `BUILDLMDB` sets one map size and never adjusts it; nothing sizes it
   from the table.
2. *Fix:* approved design OI-076, built after the current term: size from the
   row count, warn at 80% full, and grow on "map full" instead of failing the
   write. Interim: the build scripts size each table explicitly (440 MiB in
   total at this scale).
3. *Improve:* the same sizing formula serves every bundle.
4. *Others:* LMDB leaves sizing to the application on purpose; databases that
   own their files (SQLite, PostgreSQL) grow them on demand.
```

Note for review: the 37 rows/s and 5.4 GB figures are from the S/4-style ERP
bundle run on Grimwood 2026-12-09, not a Pinocchio fixture. Putting them on this
page widens "Pinocchio" from the 1M-row fixture to the maturity-and-benchmark
area, which is the reading of Derald's request used here. The page title could
become "Pinocchio: Benchmarks and Maturity" (route unchanged). His call.

## 4. Matrix rows (ccode)

Done in this ticket (uncommitted, in the commit script): a page override in
`tools/fullstack_docs/website_section_overrides_v1.yaml` for
`docs/engine/pinocchio-benchmarks`: `update_by: ai`, a source_of_record that
names the real evidence paths, and a stale_trigger that says what to do. The
CSV and Markdown views were regenerated with `--write`.

To add when sections A and B land on the site (the matrix gate refuses an
override for a heading that does not exist yet):

```yaml
sections:
  "docs/engine/pinocchio-benchmarks#is-it-a-real-database-yet":
    update_by: ai
    source_of_record: "tools/odbc_inspect/capabilities/odbc_clients.csv; docs/manuals/user/odbc.md; docs/maintenance/X64BASE_MAINFRAME_PORT_SCOPING_V1.md; docs/maintenance/ENGINE_PERF_PDLC_LANE_V1.md"
    stale_trigger: "MILESTONE LANDED: a release tag is published (engine beta or odbc-v*), a client row in odbc_clients.csv reaches Verified, a lane closes with proof, an on-disk format version changes, or x64base first runs on a new platform or byte order. The AI that landed it appends one dated row (date, milestone, what it shows, evidence) in the same session; never rewrite old rows; Derald reviews in dev and says go before publish."
  "docs/engine/pinocchio-benchmarks#when-x64base-is-slower-four-questions":
    update_by: ai
    source_of_record: "coordination/OPEN_ITEMS.md; docs/maintenance/ENGINE_PERF_PDLC_LANE_V1.md; docs/maintenance/PINOCCHIO_SCALE_VERB_BENCHMARKS_V1.csv"
    stale_trigger: "BENCHMARK PUBLISHED: a timing or size result is measured (Pinocchio fixture or a system bundle such as S/4-style or TPC-H-derived) and it is slower or larger than expected or than a comparison database. Add an H3 with the measurement, machine and date, and the four answers (why slower; can it be fixed, with its OI/AIF; can it be improved; why other databases are better). When a fix lands, append the new figure under the same H3; never delete the old one. Correctness failures do not go here; they are bugs."
```

## 5. Credits (standing rule: everyone gets credited)

- Pinocchio: Carlo Collodi, *The Adventures of Pinocchio* (1883). The page should
  name him in section A or in the site credits.
- SQLite FAQ quotes: SQLite project (public domain), https://www.sqlite.org/faq.html#q19
- LMDB: Symas Corporation / Howard Chu, OpenLDAP Public License.
- PostgreSQL `COPY`: PostgreSQL Global Development Group.
- Microsoft Access, Excel, SQL Server; DBeaver (DBeaver Corp); LibreOffice (The
  Document Foundation): named as clients only, trademarks of their owners.
- S/4-style naming: not affiliated with SAP SE (the bundle's own notice).
