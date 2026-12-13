# Pinocchio page: maturity milestones and slower-result lessons (DRAFT V1)

Status: DRAFT for Derald's review (revised 2026-12-09 PT: slow-result lessons are footnotes, no rename). Nothing here is on the site. Ticket: OI-079
(`coordination/OPEN_ITEMS.md`). Written 2026-12-09 PT by Claude (thread "Update
the Pinocchio section for maturity milestones"), from Derald's request of
2026-12-09 PT.

> **Superseded as a whole 2026-12-11 (Derald: "this is beautiful - make it so").** The
> page is now a scorecard of x64base against mature systems (TPC-derived vs DuckDB and
> SQLite, SQLite oracles, ODBC clients, byte order and IBM Z) with lesson footnotes, class
> `maintained`, re-checked at every full-stack push (site freshness contract
> `pinocchio-scorecard-review`). The live page is the authority; this draft is history.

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

> **Superseded 2026-12-11 (Derald: "do it -- i hate drift").** Section A
> landed as a VIEW of the accomplishments ledger, not a hand-typed table: the
> page's "Is it a real database yet?" section renders `{{LEDGER:maturity}}`
> from SYSACCOMP entries carrying view `maturity`. All six rows below are ledger
> entries, anchored to the commits and tags named here (the Excel/Access row to
> 5c8b3c5ff and 430e5f044). New milestones go into
> `dottalkpp/data/scripts/metadata/SYSACCOMP_IMPORT_v1.csv`, never onto the page.
> Section 3 (slow-result footnotes) is unaffected and still open.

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
the others: those results below carry a footnote saying why, and the ticket
that tracks the fix.
```

## 3. Slower results: a footnote on the result, not a section (revised 2026-12-09 PT)

Derald's ruling, 2026-12-09 8:39 PM PT: the slow-result lesson is NOT a section
and NOT part of the page title. It is a footnote to the result it explains,
with a note of the OI ticket. Correctness stays pass/fail and gets no footnote
here (a wrong answer is a bug).

Each footnote answers the four questions in a sentence or two each: why it is
slower; can it be fixed (the OI or AIF number); can it be improved; why other
databases do better. When a fix lands, the new figure is appended next to the
old one and the footnote gains one line; nothing is deleted.

The site renders GitHub-style footnotes (`remark-gfm` in `lib/mdx.ts`), so the
markup is `[^n]`. No page on the site uses them yet; this would be the first.

Proposed results block (appended after "Engine performance lane", as new
evidence under the existing append-only rule):

```mdx
## S/4-style ERP bundle, scale 0.01 (2026-12-09)

Synthetic SAP-style ERP data (not affiliated with SAP SE): about 36,000 rows in
43 tables, built and queried on the attested machine. Correctness: 43 of 43
table counts match the generator, and the SQLite oracle matched 15 of 16
queries (the 16th needs `EXISTS` inside a larger `WHERE`, OI-078).

| Measurement | Result |
| --- | ---: |
| `IMPORTSQL FILE` load, all 43 tables | 970 s, about 37 rows/s[^import] |
| LMDB index environments on disk, default map size | 5.4 GB for 6 MB of data[^lmdbsize] |

[^import]: Why slower: under investigation in OI-077 (profile first, then a
fix plan). Suspects: the indexes (Derald's first guess) and per-row commits; the
rate is close to the SQLite FAQ's "a few dozen transactions per second" for one
transaction per row. Fix: OI-077.
Improve: batch rows per write, build indexes once at the end. Others: the
SQLite FAQ says it "will easily do 50,000 or more INSERT statements per second"
inside one transaction; PostgreSQL has `COPY` for bulk loads.

[^lmdbsize]: Why larger: `BUILDLMDB` uses one fixed map size (128 MiB default),
and on Windows the data file takes the full map size on disk. Fix: OI-076
(approved: size from the row count, warn at 80%, grow when full). Improve: the
build scripts already size each table (440 MiB in total here). Others: LMDB
leaves sizing to the application on purpose; SQLite and PostgreSQL grow their
files on demand.
```

The page title stays "Pinocchio Engine Benchmarks". No rename.

## 4. Matrix rows (ccode)

Done in commit `dc96bf54e` (amended by the footnote ruling): a page override in
`tools/fullstack_docs/website_section_overrides_v1.yaml` for
`docs/engine/pinocchio-benchmarks`: `update_by: ai`, a source_of_record that
names the real evidence paths, and a stale_trigger that says what to do. The
CSV and Markdown views were regenerated with `--write`.

To add when section A lands on the site (the matrix gate refuses an
override for a heading that does not exist yet):

```yaml
sections:
  "docs/engine/pinocchio-benchmarks#is-it-a-real-database-yet":
    update_by: ai
    source_of_record: "tools/odbc_inspect/capabilities/odbc_clients.csv; docs/manuals/user/odbc.md; docs/maintenance/X64BASE_MAINFRAME_PORT_SCOPING_V1.md; docs/maintenance/ENGINE_PERF_PDLC_LANE_V1.md"
    stale_trigger: "MILESTONE LANDED: a release tag is published (engine beta or odbc-v*), a client row in odbc_clients.csv reaches Verified, a lane closes with proof, an on-disk format version changes, or x64base first runs on a new platform or byte order. The AI that landed it appends one dated row (date, milestone, what it shows, evidence) in the same session; never rewrite old rows; Derald reviews in dev and says go before publish."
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
