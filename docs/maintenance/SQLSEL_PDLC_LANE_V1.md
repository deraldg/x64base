# SQLSEL Product Lane -- PDLC Charter and Official Plan of Record

**Status:** `active_development`
**Owner:** `member.derald` - **Steward/author:** `member.ai.claude.cowork`
**Intake:** AIF-074 - **Claim:** `coordination/aif/AIF-074.claim` - **Run:** `SQLGOLD-SCOPING-20260729`
**Parent project:** `project.x64base.runtime` - **Own project:** `project.x64base.sqlsel`,
PROMOTED 2026-09-10 by owner ruling per AIF-040 doctrine; registered in
`labtalk/registries/projects.yaml`
**Plan of record:** `IMPLEMENTATION_PLAN_SQLSEL_V1_20260729.md` in the AIF-074 change
package, summarized in Sec. 4. **THE PACKAGE PATH THIS LINE CARRIED IS NOT IN THE TREE.**
It named `outputs/2026-07-29_claude_gold_standard_sql_integration/`; measured 2026-09-10,
`outputs/` does not exist at the repository root at all, and
`git ls-files "*IMPLEMENTATION_PLAN_SQLSEL*"` returns EMPTY -- so the plan was never
tracked in this repository rather than moved or deleted. The distinction matters because
it changes the remedy: there is nothing to locate in history, only a document that lived
in a working directory and was cited as though it had been committed. The `cited-paths` gate never
flagged it because the token ends in `/` and reads as a directory rather than a file. So
the charter's own Plan of Record has been unreachable for six weeks, and Sec. 4 -- which
is IN this document and IS current -- has been carrying the load alone. Locating or
re-deriving the plan is an open item; until then Sec. 4 is the plan of record in fact.

---

## 1. Lane identity and lifecycle placement

SQLSEL is the **set-oriented SQL surface of the x64base Open Relationship Platform**
(ruling R11): a consumer library over the engine (R10), peer to the native REL browse
family, x64/XDBF + CDX->LMDB only (R4).

Lifecycle placement per `SDLC_FAST_START_SEED_V1.md`:

| Layer | Owning lifecycle |
|---|---|
| Engine seams, mode, statement surface, DML (phases P0-P5) | **DotTalk++ SDLC**, each phase run as a full **PDLC** (analyze -> design -> code -> test/debug -> document -> maintain) |
| Product packaging: library identity, own manual family, HELP, website claims, LabTalk lessons (phase P6) | **PDLC**, gated on the SDLC evidence beneath it -- PDLC cannot outrun SDLC proof |

## 2. Rulings ledger (owner rulings binding on this lane)

| # | Ruling |
|---|---|
| R1 | OG SQL effort predates engine maturity; **start new, keep the `SQLSEL` name**; the corpus scripts' intended `SQLSEL SELECT ... FROM ...` form becomes the real contract |
| R2 | Engine-mechanics assimilation precedes SQL design (survey Part 1 done; remaining items fold into each phase's analyze step) |
| R3 | **No wheel reinvention.** Consume proven implementations (locks, WAL, tuple system, expr/); a named, verified gap is the only license for new machinery |
| R4 | **x64/XDBF flavor only**; x32 only if free via shared seams |
| R5 | Clause identities via `@dottalk.subusage`: `sqlsel.select`, `sqlsel.from`, `sqlsel.where`, ... -- grammar introspectable from the engine |
| R6 | **SQL mode**: `SELECT` aliases to SQLSEL in SQL mode; native `SELECT` untouched in native mode; canonical names mode-invariant, only aliases modal |
| R7 | Mode switch: **`SET MODE SQL\|NATIVE\|OTHER`**; open enum; session-only; prompt-marked; never persisted in workspace files |
| R8 | SQL mode **hard-blocks** `REL`/`SET RELATION`/auto-refresh with corrective errors |
| R9 | `DELETE` modal alias **after** SQLSEL proves the pattern (plan: P5) |
| R10 | **SQLSEL is a consumer; the engine is core.** Own library + manuals via the same harvest pipeline; anything the engine lacks, the engine gains through its own gates |
| R11 | **Open relationship platform**: REL, SQLSEL, future consumers (graph, CODASYL) are peers over shared engine seams |
| R12 | **expr is the preferred expression engine** (owner, 2026-07-29). A simpler boolean evaluator exists beside it; all SQLSEL evaluation routes through expr, and the two-evaluators defect (RT-02/RT-02a, three runtime sightings) is engine consolidation work, not something to code around |
| R13 | CALC, CALCWRITE, and REPLACE already carry table buffering for recovery/commit/recall (owner note, 2026-07-29) -- SQLSEL DML consumes an already-buffered seam; statement-scoped wiring is the only new part |
| R14 | **No OS-dependent code baked into lane deliverables** (owner, 2026-07-29). Portable standard C++ only; where a platform seam is unavoidable, use the tree's existing guarded-code convention, never inline platform assumptions. MSVC and WSL builds are both first-class |
| R15 | **Mission to completion** (owner, 2026-07-29): delay and restart degrade team performance. Within a phase, execute unblocked items continuously; do not park work awaiting ceremony. Blocked items (owner rulings) queue without stalling the rest |
| R17 | **Two relational methodologies, reported distinctly** (owner, 2026-07-29). x64base carries TWO relation-facing surfaces over the same engine seams -- similar but different, peers not replacements (R11). **(a) REL / RelTalk:** cursor-oriented; correlated expansion from the CURRENT parent record; session-stateful (current area, record pointer, active order, filter); browse primitive by ruling (OQ-3); result is a traversal projection. **(b) SQLSEL:** set-oriented; statement-scoped; mode-gated (R7); ignores session filter/cursor state (R16b); result is a row set. **Shared beneath both:** catalog/dtschema, `cli::workarea_util` resolution, typed equality (P1.4), PRIMARY/UNIQUE keys (P1.1), the TupleRow carrier + type surface (P1.2), scan-limit honesty (P1.3), locking + TABLE BUFFER/WAL. **Reporting rule:** no publication surface (manual, HELP, website, curriculum, evidence caption) may let one methodology's claims stand for the other's behavior; where both are in scope, present the contrast explicitly. A side-by-side comparison table is a P6 deliverable and a natural teaching asset (cursor-vs-set is the curriculum's core lesson) |
| R16 | **Orthogonality at the apex** (owner, 2026-07-29): design axes must not entangle. Derived rulings, closing four open questions at once: (a) **OQ-2 CLOSED** -- blank-is-a-value; the value model is ENGINE-owned and mode-invariant; no NULL literal in v1 (NULL semantics would entangle mode with data meaning; may return as its own lane). UNBLOCKS P1.2. (b) **SET FILTER stance CLOSED** -- SQL statements ignore session filter state; statement semantics and session state are separate axes; stated in the SQLSEL contract. (c) **Bare `SQL` CLOSED** -- retired; mode switching has exactly one owner, `SET MODE` (R7); no overlapping verbs. Closes P2.4. (d) **Null-concat silence CLOSED** -- report, never silently coerce; error state and value state are separate axes (a blank VALUE concatenates as itself per (a); an evaluation FAILURE reports). Unblocks the P1.6 item. Product name (P6) remains open -- non-semantic, no orthogonality stake |
| R25 | **Platinum PRICED AND DEFERRED: engine-wide evaluator unification (2026-07-29).** The end state that permanently kills the two-families split is moving EVERY reader -- `DISPLAY`, `COUNT FOR`, `LOCATE`, `SCAN`, `SET FILTER` -- onto one evaluator, which would close OQ on SMARTLIST as a side effect because there would be only one way to read a row. It is deferred as PLATINUM on evidence, not nerves: those are the hottest paths in the engine and `PHASE0_DECODE_COST` already publishes the floor (SUM ~19.5s, COUNT FOR 3-term ~70.5s over the 1,000,000-row pinocchio fixture). Building a `TupleRow` per record across a million rows is unlikely to be free, and that benchmark would show it immediately; the blast radius is every scan command in a shipped engine, each needing its own regression. **A legitimate cheaper destination exists and should not be treated as failure:** if the benchmark shows tuple construction is fine on small tables and unacceptable at scale, the honest end state is a DOCUMENTED RULE assigning each command to a family, enforced by a gate, with SMARTLIST assigned deliberately instead of accidentally. That also closes the open SMARTLIST question, at a fraction of the cost |
| R26 | **FULL MODERN RELATIONAL ALGEBRA IS IN SCOPE (owner ruling, 2026-07-30; widened from the joins-only reading the same day).** The lane implements the complete algebra a modern relational engine is expected to offer, not a subset: selection and projection (P3, done); rename via aliases (P4.1); the full join family INNER / LEFT / RIGHT / FULL / CROSS (P4.0a-P4.4); DISTINCT and the set operations UNION / UNION ALL / INTERSECT / EXCEPT (P4.5); grouping and aggregation GROUP BY / HAVING / COUNT / SUM / AVG / MIN / MAX (P4.6); and subqueries, scalar and IN / EXISTS, uncorrelated then correlated (P4.7). Relational DIVISION gets no operator of its own because SQL has none -- it is expressed as NOT EXISTS over NOT EXISTS, so it becomes available with P4.7 rather than being invented. The owner accepted the stated cost: this ROUGHLY DOUBLES the lane, and P4.6 and P4.7 each raise a semantic question x64base has not answered before (OQ-10, OQ-12). Scope is now closed at the algebra boundary -- DML and transactions remain P5, and anything beyond the algebra (window functions, CTEs, recursive queries) is a later lane, not a silent extension of this ruling |
| R27 | **Declared relations are an OPTIMIZATION HINT, never a precondition (owner ruling, 2026-07-30; resolves the stale P4 roll-up row).** A join matches rows from its ON clause alone (R21), so any two OPEN tables join on any comparable columns with no prior SET RELATION and no registry lookup. Where a declared relation with a usable index happens to exist for the pair, P4.2 may use it to seek instead of scan -- same answers, faster path, and the path is REPORTED either way. SQLsel is therefore NOT a front end onto RelTalk; the two are independent surfaces over the same store. Requiring a declared edge, or silently inferring an ON clause from one, is rejected: it would make a correct SQL statement fail for a reason SQL has no vocabulary to explain |
| R28 | **OQ-10 RULED: aggregates SKIP blanks and REPORT the count (owner ruling, 2026-07-30).** Blank remains a value (R16 untouched), but a blank numeric field holds SPACES, and spaces are not a number -- reading them as zero INVENTS a data point nobody entered. Blanks are therefore excluded from numeric aggregation because they are NOT NUMERIC, not because they are null; this is a typing argument, not a NULL argument, which is why it does not reopen OQ-2. Every aggregate over a column containing blanks REPORTS the split -- `AVG(SALARY) = 50000.00 (160 of 200 rows carried a value; 40 blank)` -- following R22 (marker plus count) and P4.2 (access path reported every time): when a semantic choice is invisible in the output, PRINT IT. Decision scope confirmed by decomposition: `COUNT(*)` and `SUM` return identical answers under either rule (adding zeros changes no sum), so only `AVG`, `MIN` and `COUNT(col)` diverge. `MIN` is the sharpest case -- blanks-as-zero reports a lowest salary of $0 belonging to no employee. Keeps the SQLite oracle green at G4f with no per-case hand expectations |
| R29 | **NULL-READINESS: ship gold, pre-shape for platinum (owner ruling, 2026-07-30 -- "measure twice, cut once").** Stored NULL with three-valued logic is NOT implemented and NOT scheduled; R28 governs behavior today. But every schema, interface, contract and code path authored from here is SHAPED so that adding NULL later is an EXTENSION, not a rewrite. Rationale recorded so the discipline is not mistaken for a commitment to implement: NULL cannot retroactively disambiguate blanks already on disk (the 200 STUDENTS records carry no bit distinguishing "zero" from "never entered", and no later feature recovers information never stored), so a NULL lane would still owe an R28 ruling for legacy data AND would add a second regime on top of it. Sequencing also argues against implementing now: three-valued logic would sit on an expression engine that as of 2026-07-30 cannot parse `ALLTRIM(CVAL) = "ALPHA"` in the tuple path (ED-01) and loses `EMPTY()`'s type in the classic path (ED-02). Fix the foundation first. The readiness SEAMS are enumerated as standing discipline 6 |
| R24 | **P4.0 is seam-based, and the harness comes first (2026-07-29).** Load-bearing finding from the P4 survey: `expr::compile_bool_predicate(area, ...)` and `eval_bool_compiled(pred, area, ...)` **bind to a single `DbArea`**. A join's `WHERE` referencing both tables cannot be evaluated by the path SQLsel ships today. The multi-area evaluator is `expr_tuple_glue`, bound to `TupleRow`. That forces a choice that was NOT visible when R21 was ruled: SQLsel either keeps TWO evaluators (DbArea when unjoined, tuple when joined) or migrates wholly. **Two evaluators is option C one level down** -- the same `WHERE` could resolve fields or coerce types differently depending on whether a JOIN appears in the statement -- so it is rejected on the same evidence. Decisions: **(a)** P4.0 migrates SQLsel's `WHERE` to the tuple-bound evaluator with `overlay_table_buffer=false` to preserve R18 committed truth, gated by re-running G3 -- if the SQLite oracle still matches row-for-row, the migration changed nothing, which is the payoff for having built that gate; **(b)** P4.0 introduces a predicate-evaluation SEAM (one interface, two implementations) rather than a direct call, because the seam is what makes platinum reachable incrementally instead of as a rewrite; **(c)** the DIFFERENTIAL HARNESS is built BEFORE the seam. Rationale for (c) is asymmetry: agreement everywhere makes the migration mechanical and platinum cheaper to price, disagreement is a finding on the scale of the two-families work and arrives before a seam locks anything in. Either answer outvalues the harness. Scope and cost: `docs/maintenance/EVALUATOR_DIFFERENTIAL_HARNESS_SCOPE_V1.md`. **Standing caveat, recorded so it can be enforced:** a seam WITHOUT the harness is speculative generality -- an abstraction carried for a future that never arrives, which is its own defect. If the harness slips indefinitely, the honest verdict is that the point solution should have been taken |
| R23 | **How to put decisions to the owner (owner instruction, 2026-07-29).** Two standing rules. **(1) Present GOOD / BETTER / BEST**, a quality ladder with each rung priced, not flat alternatives with the recommendation buried in prose. The owner is choosing a tier, not decoding an essay. **(2) WE ALWAYS GO GOLD UNLESS THE COST IS PLATINUM.** High quality is the DEFAULT, not a thing to be re-justified each time; stop asking the owner to re-authorize doing it properly. The only thing worth escalating is when a rung's cost is disproportionate -- and then say so plainly, with the evidence that makes it platinum (a benchmark, a blast radius, a governance burden that never ends). Corollary: an option must not be dressed as "good" when this lane's own evidence says it is defective -- if a rung reintroduces a known defect class, it is not a rung, it is a warning |
| R21a | **Survey correction, owner-supplied 2026-07-29: `join_engine.cpp` exists, and it does NOT contain a join algorithm.** My P4 survey read `cmd_relations.cpp` and missed `src/cli/join_engine.cpp` entirely; the owner supplied the full chain (`shell_commands.cpp:307` -> `cmd_rel.cpp:132` -> `cmd_relations.cpp:653` -> `join_engine.cpp` -> HELP at `helpdata_messages.cpp:2031`). Reading it: 3.6 KB, `layer: helper`, and its own header states that after "the true join enumerator change, REL JOIN delegates to `relations_api::enum_emit_for_current_parent()` (same behavior as REL ENUM)", with the legacy single-current-row form preserved as `REL JOIN ONE` via `join_emit_one_for_current_parent()`. It also carries a `WorkAreaCursorRestore` guard. So it is a DELEGATION HOOK plus cursor restoration, not set matching. **This CONFIRMS R21 rather than overturning it:** there is no set-matching machinery to reuse, so P4 must still build its own, and the estimate stands. Full grammar, which is richer than the charter recorded: `REL JOIN [ONE] [DISTINCT\|ALL] [LIMIT <n>] [<child-chain>...] TUPLE <fields>`. Worth noting for its own sake: a file named `join_engine.cpp` that contains no join engine is the same name-versus-reality gap this lane logged seven times on 2026-07-29 |
| R21b | **Two registration gaps found alongside R21a, both the class this lane keeps closing.** (1) `REGRESSION RELJOIN` is registered in the curated catalog (`cmd_regression.cpp:134`) and points at `main\rel_join_enum_regression.dts` -- a 12-test suite that is **UNTRACKED**. A fresh clone can list the regression and cannot run it, which is a documented-not-honoured failure at the fixture layer rather than the contract layer. Promote or the catalog entry is a promise the repo cannot keep. (2) A bare `JOIN` sits in `fox_standard_catalog.cpp:3122` with **no `registry().add("JOIN")` anywhere** -- catalog-only, no runnable command. Owner assessment is stale historical evidence; either way it is a phantom, and `shortcut_target_gate.py`'s sibling check (does every catalogued name resolve to a registered command?) would have caught it |
| R21 | **P4 joins take their own set-matching path (owner ruling on OQ-4, option B, 2026-07-29).** `SELECT ... JOIN ... ON a.x = b.y` matches any two columns AD HOC -- no `REL ADD` required, no declared relation consulted. Inner side is index-assisted via `CdxBackend::seek` when the ON key has a usable tag, falling back to a scan, and the chosen access path is REPORTED on every join exactly as ORDER BY reports its own (silent degradation is forbidden). This keeps the two relational methodologies distinct as R17 requires and as the corrected website now states: REL is DECLARED TRAVERSAL along configured paths, SQLsel JOIN is SET MATCHING on arbitrary keys. Option C (hybrid: use REL when one happens to exist) was rejected on this lane's own evidence -- every buffer-visibility defect found on 2026-07-29 lived at a seam where two paths answered one question differently. Consequence: the join's inner-side lookup IS the first production `seek()` consumer, so P1.5 is absorbed into P4 rather than done separately |
| R22 | **LEFT JOIN ships with an explicit unmatched marker (owner ruling on OQ-5, 2026-07-29).** x64base has no NULL (R16 closed OQ-2: blank is a value), so unmatched right-side columns must NOT render as blanks -- that would be indistinguishable from genuine blank data. They render with a distinct marker instead. The owner accepted the stated cost: this INVENTS A DISPLAY CONVENTION that every other tuple-rendering surface will eventually have to honor, so the marker is defined once, in one place, and referenced -- never re-spelled per surface. Safety does not rest on the marker alone: every LEFT JOIN also REPORTS how many rows were left-extended, so the count is visible even if a rendered value looks ambiguous. Oracle regressions map SQLite NULL to the marker explicitly, which documents the equivalence rather than hiding it |
| OQ-4 | **RULED -- see R21.** Original text kept because the survey finding behind it is the reusable part: | Survey finding (2026-07-29): the engine ALREADY produces join-shaped rows. `REL JOIN <path> TUPLE <expr>` walks the declared relation graph and emits one row per leaf combination -- observed live, one STUDENTS row expanding to 7 rows across `enroll -> classes -> tassign -> teachers`. What is missing is not the ability to combine tables; it is SQL syntax and AD-HOC key matching (SQL joins any two columns on demand; REL follows paths declared in advance by `REL ADD`). Three ways to build `SELECT ... JOIN ... ON`: **(A)** compile it down to declared traversal -- cheapest, reuses proven machinery, but a user must `REL ADD` before joining, which no SQL user expects, and it blurs the two methodologies R17 requires be reported distinctly; **(B)** its own set-matching path, index-assisted on the inner side via `CdxBackend::seek` -- honest SQL semantics, ad-hoc keys, no pre-declaration, keeps REL as declared traversal and SQLsel JOIN as set matching, and its inner-side lookup is the natural first production `seek()` consumer already scheduled as P1.5; **(C)** hybrid -- use a declared relation when one happens to exist, else fall back. **(C) is recommended AGAINST on this lane's own evidence:** every buffer-visibility defect found today lived at exactly such a seam, where two paths answered the same question differently, and a join that silently changes strategy could return different row counts for the same query depending on session state |
| OQ-5 | **RULED -- see R22.** Original statement of the problem kept: | R16 closed OQ-2 as blank-is-a-value: x64base has no NULL. SQL LEFT JOIN fills unmatched right-side columns with NULL, so a literal implementation would emit blanks INDISTINGUISHABLE from genuine blank data -- a wrong answer that looks like an answer, the exact defect class this lane closed three times. Options: INNER-only in the first slice with LEFT deferred until unmatched representation is ruled; or define a distinct unmatched marker and report it. Recommendation: INNER first |
| R20 | **`SQLSEL` contract flipped `experimental` -> `supported`** (2026-07-29), the act that publishes the surface. Earned by: G3 closed on an in-run SQLite oracle; regression authored AND registered (`SQLSEL_SELECT_V1`, curated catalog); statement semantics frozen per R16b (names its own table, ignores session filter and cursor state, restores every cursor, reads committed truth per R18); every failure path corrective rather than silent. Flipped in three places at once -- the `@dottalk.usage` contract in `cmd_sql_select.cpp` and the `@dottalk.file` headers of `sqlsel_statement.{hpp,cpp}` -- because a surface that is supported in one header and experimental in another is exactly the between-files disagreement this lane spent the day finding. NOT yet supported and still absent from the grammar: joins, GROUP BY, expression projection, DML, the SQL-mode `SELECT` alias |
| R19 | **Product name: `SQLsel`** (owner, 2026-07-29). Capital SQL, lowercase sel. The last open P6 question is closed -- no new name, no "SQLTalk"; the working name IS the product name. `SQLSEL` remains the CLI verb as typed (commands render uppercase by convention); `SQLsel` is the product/brand form for manuals, HELP prose, website, and curriculum. Use the brand form in prose and the verb form in syntax |
| R18 | **TABLE BUFFER visibility split** (AIF-074 follow-up, 2026-07-29): `TUP`/`TUPLE` are preview surfaces and may overlay uncommitted TABLE BUFFER edits; `SQLSEL SELECT` is statement-scoped and reads committed table truth until SQLSEL DML is promoted. Projection and WHERE for one SQLSEL statement must observe the same committed source. |

Catalog ruling: `.dtschema` is the catalog, read declaratively in SQL mode (RELATION
lines = join edges; machinery blocked per R8); `.graph` only ever as a **generated**
projection, never a hand-authored sibling authority.

## 3. Standing disciplines (adopted, enforced per phase)

1. **`consumes:` / `searched-and-absent:`** on every component in every design doc. No
   third value. (PDLC analyze-phase enforcement; see the AIF-074 pattern/proof doc.)
2. **Definition of done** per `AI_ENGINEERING_STANDARDS_SEED_V1.md` Sec. 3, all eight
   items, per phase: contracts (authored `experimental`, flipped `supported` only at a
   green gate -- the flip is the publish), regression authored+registered, proofs.yaml
   `runtime_observed` rows, RUN row, intake row update, closeout with envelope, lane-doc
   update, runbook where an operational surface is left.
3. **Delivery:** Outside-AI change packages; owner applies/commits; long builds are
   operator handoffs with recorded command/exit/artifact evidence.
4. **ASCII only, no em-dashes**, verified by grep before delivery.
5. **`contract_parser_gate.py`** (AIF-073 package) stays clean tree-wide at every gate.
6. **NULL-readiness seams (R29).** Mark every seam with a greppable `NULL-READY:` comment
   (`// NULL-READY:` in C++, `&& NULL-READY:` in DotTalk) so ONE grep produces the platinum
   work list instead of an archaeology exercise. Six seams, all cost-free today:
   a. **Predicate results are an ENUM, never `bool`.** The P4.0b evaluator seam returns
      `{TRUE, FALSE, ERROR}` so `UNKNOWN` is an added enumerator, not a signature change
      rippling through every caller. EVALDIFF already reports T/F/E, so the tri-state shape
      is proven in the harness before it is needed in the engine.
   b. **Cell carriers keep a kind tag** even while exactly one kind is legal, so a NULL kind
      is an added enumerator rather than a type change in `TupleRow`.
   c. **Aggregate accumulators track rows-seen and values-seen SEPARATELY.** R28's reporting
      requirement already forces both counters, so the bookkeeping NULL would need arrives
      free and proven.
   d. **One absent-rendering function.** R22's unmatched marker and any future NULL are
      DISTINCT CONCEPTS (produced-absent vs stored-absent) that render through a SINGLE
      routine, so NULL cannot introduce a second display convention.
   e. **Schema vocabulary reserves nullability** in the DDL/dtschema path even while only
      `NOT NULL` is accepted, so schemas authored now need no rewrite. Coordinate with
      `DDL_SCHEMA_PDLC_LANE_V1.md`.
   f. **Ordering decision points are marked, not ruled.** Every ORDER BY and index site
      carries a `NULL-READY:` note for the future NULLS FIRST/LAST choice, so the platinum
      lane finds the sites rather than hunting them.

## 4. Phase register (summary; the plan of record carries the detail)

| Phase | One line | Gate |
|---|---|---|
| P0 | Demote phantom SQL contracts (8 files, `supported` -> `experimental`); consolidate 5 duplicated helpers; resolve `cli::AliasRegistry`; run the AIF-073 harness | G0 |
| P1 | Engine seams: PRIMARY/UNIQUE metadata (4 consumers), TupleRow type surface + null ruling (OQ-2), truncation honesty (RDB-06), typed equality, first production `seek()` consumer (+PS-01 gate), P1.6 route projection/print expression terms through expr (R12; until it lands, SQLSEL v1 projection is bare columns only with corrective errors) | G1 |
| P2 | **IMPLEMENTED AND RUNTIME-OBSERVED 2026-09-03.** `sqlsel` is an explicit library target. `SET MODE SQL\|NATIVE` is session-only and prompt-visible; SQL mode routes SELECT/INSERT/UPDATE/DELETE/BEGIN/COMMIT/ROLLBACK, blocks native REL state, and disables native expression fallback. `SQLMODE_SMOKE` pins both directions and refusal behavior | G2 GREEN: 2/2 |
| P4.0a | **IMPLEMENTED 2026-07-30; parity repaired, machine-gated, and default-suite promoted 2026-09-03.** Permanent `EVALDIFF` observer + typed, self-erasing SANDBOX fixture. The original RED result remains historical evidence: it found ED-01/ED-02 and three shared silent-wrong-answer cases. The 2026-09-03 repair added function-call and logical-literal AST support, preserved end-of-input refusal, carried deleted/type metadata into TupleRow, and made unknown fields and incompatible numeric/string comparisons report. `REGRESSION EVALDIFF` checks the exact ordered 22-case predicate and truth/error vector, not parity alone: 17 valid cases, 5 fail-closed controls, two cursor guards. Changing the numeric equality case from 12.5 to 13.5 produced validator FAIL and canonical invalid-argument status; the intact fixture returned PASS and success. Promotion closes a measured default-suite hole: no other default spec compares both evaluator paths or pins these repaired truth vectors | G4.0a HARNESS CLOSED / EXACT CORRECTNESS VECTOR GREEN / DEFAULT SUITE |
| P4.0b | **IMPLEMENTED, RUNTIME-OBSERVED, AND DEFAULT-SUITE PROMOTED 2026-09-03.** SQLsel `WHERE` compiles once through the repaired AST and evaluates committed-truth TupleRows through a `{TRUE,FALSE,ERROR}` seam. Unknown fields and incompatible comparisons fail closed. `REGRESSION SQLSEL_SELECT_V1` machine-compares 11 marked row sets with SQLite and requires three cursor guards, eight refusal messages, two LIMIT reports and four sort-path reports; the function predicate and both fail-closed cases are included. Promotion closes the measured hole that the old default suite invoked `SQLSEL HELP` but executed no SQLsel statement | G3 MACHINE VALIDATOR GREEN; MUTATION RED OBSERVED; DEFAULT SUITE |
| P4.1 | **IMPLEMENTED, RUNTIME-OBSERVED, AND DEFAULT-SUITE PROMOTED 2026-09-03.** INNER JOIN is ad-hoc typed set matching and does not consult REL/SET RELATION. Tables resolve inside the current workspace; aliases, joined WHERE, ORDER BY/LIMIT, COUNT(*), cursor neutrality, row multiplication, and an always-reported access path are machine-gated against SQLite | G4a GREEN: 4/4; mutation RED observed; DEFAULT SUITE |
| P4.2 | **IMPLEMENTED AND RUNTIME-OBSERVED 2026-09-03.** When the inner ON field is the active tag of an attached CDX/LMDB index, SQLsel probes `IndexManager::seek()` once per non-deleted outer row, walks every duplicate-key record, and re-verifies each landed DBF row with the same ON comparison. An unavailable or throwing probe rolls back that outer row's partial candidates and scans it instead. With no usable active tag, the P4.1 nested loop remains the full fallback. Every statement reports `CDX seek`, `nested-loop scan`, or the honest hybrid. The default JOIN fixture runs two oracle pairs through CDX seek and two through scan; its validator requires exactly that 2/2 split and refuses hybrid. Disabling the active tag preserved the row oracle but produced validator FAIL and canonical invalid-argument status | G4b GREEN: same SQLite rows on both paths; path split asserted; mutation RED observed |
| P4.3 | **IMPLEMENTED AND RUNTIME-OBSERVED 2026-09-03.** LEFT JOIN carries produced absence as `TupleCellKind::ProducedAbsent`, renders through the one `<UNMATCHED>` seam, and evaluates post-extension WHERE with TRUE/FALSE/UNKNOWN. Genuine blanks and stored marker text remain present values. Fence, CDX/scan paths, extension counts, cursor/FLOCK preservation, and SQLite rows are pinned | G4c GREEN: SQLSEL_LEFT_JOIN 7/7 |
| P4.4 | **IMPLEMENTED AND RUNTIME-OBSERVED 2026-09-03.** RIGHT/FULL/CROSS two-table forms share typed ON/WHERE, read fences, cursor guards, and path reports. RIGHT/FULL outer WHERE now uses UNKNOWN correctly; CROSS takes no ON. Family regression includes answer/path/extension/refusal assertions | G4d GREEN: SQLSEL_JOIN_FAMILY 14/14 |
| P4.5 | **IMPLEMENTED AND RUNTIME-OBSERVED 2026-09-03.** DISTINCT, UNION, UNION ALL, INTERSECT, and EXCEPT operate on typed TupleRows. Equal arity and compatible per-column types are required; incompatible operands refuse instead of coercing. INTERSECT precedence and duplicate behavior are oracle-pinned | G4e GREEN: SQLSEL_SET_OPS 7/7; mutation RED observed |
| P4.6 | **IMPLEMENTED AND RUNTIME-OBSERVED 2026-09-03.** GROUP BY/HAVING and COUNT/SUM/AVG/MIN/MAX consume SQLsel-produced typed rows, including joined rows. Per R28 numeric blanks are skipped rather than invented as zero, and the contributing/blank split is reported | G4f GREEN: SQLSEL_AGGREGATES 7/7; mutation RED observed |
| P4.7 | **IMPLEMENTED AND RUNTIME-OBSERVED 2026-09-03.** Scalar, IN/NOT IN, EXISTS/NOT EXISTS, uncorrelated caching, correlated single-table outer binding, and relational division by nested NOT EXISTS. Scalar cardinality/type failures refuse; correlated work reports actual evaluation count. Joined outer correlation remains an explicit refusal | G4g GREEN: SQLSEL_SUBQUERIES 7/7; mutation RED observed |
| P3 | **DONE 2026-07-29.** Single-table `SELECT` (projection/WHERE/ORDER BY/LIMIT/COUNT(*)) | **G3 CLOSED** (SQLite oracle, registered `SQLSEL_SELECT_V1`) |
| P4 | **IMPLEMENTED AND RUNTIME-OBSERVED 2026-09-03.** Full R26 algebra is present. Generalized work adds typed expression projection, self/composite joins, multi-column order, and INNER/LEFT/CROSS chains across three or more sources; RIGHT/FULL remain two-table forms. The house TupleRow is the carrier throughout | G4 GREEN: 11 read/evaluator specs plus SQLMODE; 99 compared result sets/cases before DML/workspace |
| P5 | **IMPLEMENTED AND RUNTIME-OBSERVED 2026-09-03.** Typed INSERT/UPDATE/DELETE assemble existing APPEND/REPLACE/DELETE storage semantics through TableBuffer, TBJ1 WAL, owner-aware FLOCK, index maintenance, and COMMIT. Autocommit and SQL-mode BEGIN/COMMIT/ROLLBACK are atomic for one target table; read-your-writes applies to later DML while SELECT remains committed truth. Cross-table atomicity, stored NULL, and memo-field DML refuse | G5 GREEN: SQLSEL_DML 6/6 and SQLSEL_WORKSPACE 4/4; both mutation RED; MSVC and GCC/WSL |
| P6 | **USER MANUAL AND RUNTIME HELP UPDATED 2026-09-03.** The SQLsel chapter now documents the complete implemented algebra, typed TupleRow model, current-workspace resolver, SQL mode, DML, one-table transaction boundary, NULL/memo refusals, and all named gates. Source-owned usage and `sql_ref.hpp` were updated with it. Generated HELP DBFs, LabTalk lessons, evidence gallery, and public-site promotion remain separate deliberate publication work. **SCOPED 2026-09-04, AND NONE OF THE FOUR IS MECHANICAL FROM HERE.** (a) The generated HELP DBFs under `dottalkpp/data/help/` are dated 2026-09-01, BEFORE the 2026-09-03 source-owned usage update, so they are stale by construction; regenerating means `CMDHELP BUILD` against the host runtime, AND the whole `help/*.dbf` and `*.dbt` set is currently CARRYING UNCOMMITTED MODIFICATIONS from other work, so a refresh now would fuse two sessions' changes into one slice -- the thing `AI_SESSION_COORDINATION_PROTOCOL_V1.md` forbids. Refresh only from a clean help set. (b) There are NO LabTalk lessons for SQLsel: `labtalk/` holds proof RUNS only (`20260729_*` through `20260903_*`), which are evidence, not teaching. Lessons are authoring, not generation. (c) No evidence gallery exists in the tree under any name searched. (d) Public-site promotion is a separate repository-role act and never runs from the development worktree. **So G6 stays PARTIAL and the remaining work is four distinct jobs, three of them authoring or publication rather than a build step** | G6 PARTIAL: source/manual current; generated/public surfaces deferred, scoped 2026-09-04 |

Out of scope, each returning as its own lane: window functions, common table
expressions, recursive queries, x32 support, any second SQL dialect surface.
The algebra itself is IN scope in full (R26).

## 5. Open rulings, placed where they block

**SWEPT 2026-09-04 AGAINST THE TREE, and three of the four live rows had drifted.**
This table is written forward as rulings are made and had not been re-read against
the code since. Two rows understated progress (OQ-14 and SET FILTER were both
DONE and still listed as owed) and one understated the problem (the bare `SQL`
verb is still shipping against a ruling that retired it). The direction of drift
is not uniform, so a row here may not be trusted in EITHER direction without
measuring; each corrected row below names the file and line it was measured from.
Only `Product name` is unchanged, because it is an owner's call and no
measurement can move it.

**RE-SWEPT 2026-09-10, AND THAT LAST SENTENCE WAS ITSELF WRONG.** The 2026-09-04
sweep read this table against the TREE and did not read it against the RULINGS
LEDGER three sections above. Both remaining rows were already ruled: OQ-2 by
R16(a) and `Product name` by R19, both on 2026-07-29. The claim that no
measurement could move the `Product name` row was true of the code and false of
this document -- the ruling was six weeks old and sitting in section 2. So the
drift count is five of ten rows, in three different directions: understating
progress, understating a problem, and recording a made decision as an owed one.
**With those two corrected and the bare `SQL` row closed the same day, this table
now has NO open rows.** A table with no open rows is not a table that stopped
needing to be read; it is one whose next entry has to be written by whoever makes
the next ruling, and this section's history says that is exactly the step that
gets skipped.

| Ruling needed | Blocks | Proposed default |
|---|---|---|
| OQ-2 blank-vs-NULL | P1.2 (outer joins UNBLOCKED by R22) | **CLOSED BY R16(a), 2026-07-29 -- the proposed default IS the ruling, and this row has been recording a decision as though it were still owed.** R16(a) reads "OQ-2 CLOSED -- blank-is-a-value; the value model is ENGINE-owned and mode-invariant; no NULL literal in v1", and UNBLOCKS P1.2 in the same clause. What shipped agrees on three independent surfaces: SQLSEL DML REFUSES to store a null rather than inventing one (P5); LEFT JOIN carries produced absence as `TupleCellKind::ProducedAbsent` through the single `<UNMATCHED>` seam (R22, P4.3), so an absent cell is never confused with a genuine blank; and R28 SKIPS numeric blanks in aggregates rather than counting them as zero, reporting the contributing/blank split. NULL semantics may return as its own lane -- that would be a new lane, not this row. |
| OQ-10 aggregates over blank | **RULED -- see R28 (skip and report) and R29 (NULL-readiness).** Original question kept: SQL skips NULL in SUM/AVG/COUNT(col); x64base has no NULL and R16 ruled blank IS a value, so does AVG over a column containing blanks divide by 200 or by 160? Both defensible, and they differ on real data | P4.6 -- UNBLOCKED |
| OQ-11 set-operation operands | **IMPLEMENTED AT P4.5.** | Equal column count and compatible per-column TupleRow types are required. A pairing with no house comparison/equality rule is reported and refused rather than coerced |
| OQ-12 correlated subquery cost | **IMPLEMENTED AT P4.7.** | Correlated subqueries execute correctly per outer row and report the actual evaluation count. Optimization remains evidence-led rather than speculative |
| OQ-13 qualifier namespace DEPTH | **RULED BY AIF-149; current-workspace scope proven 2026-09-03.** | SQLsel qualifiers remain `alias.field`. Logical table names resolve only among areas in the current workspace; there is no dotted workspace namespace or cross-workspace statement |
| SET FILTER stance for SQL statements | **CLOSED -- MEASURED 2026-09-04, both halves hold.** | The proposed default shipped. `src/cli/sqlsel_statement.cpp` never consults a session filter on any read path, and the stance is STATED for the reader at `docs/manuals/user/sqlsel.md:86-91` under "SELECT is cursor-neutral", alongside the record pointer and REL/SET RELATION. Nothing owed |
| Bare `SQL` command disposition | **STILL OPEN, AND THIS ROW IS THE ONLY ONE IN THIS TABLE THAT UNDERSTATES ITS STATE.** P2.4 | Ruling was "retire after P0 demotion". **P0 and P2 are both closed and the retirement NEVER HAPPENED. Measured 2026-09-04: `SQL` is still registered at `src/cli/shell_commands.cpp:452` (`registry().add("SQL", ... cmd_SQL)`), and `src/cli/cmd_help.cpp:588` lists it as a HELP sub-topic while `:689` still routes `SQL`/`SQLHELP`.** The verb is live on the shipped surface against a ruling that retired it. **BUT READING `cmd_sql.cpp` CHANGES THE QUESTION, AND RETIREMENT SHOULD NOT PROCEED ON THIS ROW AS WRITTEN.** Four measurements, 2026-09-04: **(1) `SQL` IS NOT A PHANTOM.** It is a working predicate scanner over the CURRENT WORK AREA -- `SQL [COUNT] [ALL\|DELETED] [FOR <expr> \| <expr>] [VERBOSE]` -- routed through the shared DotTalk evaluator and LRU cache. Retiring it DELETES A FEATURE; it does not remove a stub. **(2) THE CONFUSION THE RETIREMENT EXISTS TO PREVENT IS ALREADY PREVENTED.** `cmd_sql.cpp` carries an AIF-074 guard that intercepts a leading `SELECT` and redirects to SQLSEL with a corrective error naming the right grammar, added precisely because `SQL SELECT ... FROM ...` would otherwise parse as a PREDICATE and report a false zero. The silent-nonsense case is closed in code. **(3) THE P0 HALF IS ALREADY DONE.** The `@dottalk.usage` contract in `cmd_sql.cpp` reads `status: experimental`, so the demotion this row makes retirement conditional on has landed; only the retirement itself is outstanding. **(4) IT IS EXERCISED BY THE DEFAULT SUITE.** `dottalkpp_non_destructive_smoke.dts:138` runs `SQL HELP` and NONDESTRUCTIVE is a default-suite spec, so retirement is a change set that includes a regression edit, not a one-line deletion. **THE RULING OWED IS THEREFORE NOT "RETIRE OR DEPRECATE" BUT "IS THE 2026-07-29 RETIREMENT STILL WANTED AT ALL"**, given that its stated rationale was discharged by the redirect guard and that the verb names a capability SQLSEL does not offer (predicate COUNT over the current area, no statement grammar). **RECOMMENDATION SUPERSEDED THE SAME DAY, ON THE OWNER'S QUESTION "does SQL actually do anything really".** The four findings above are correct and the conclusion drawn from them was not: it treated `SQL` as a capability SQLSEL lacks, without asking whether some OTHER command already had it. **`COUNT` DOES, AND MORE.** `cmd_count.cpp` documents `COUNT`, `COUNT FOR <expr>`, `COUNT WHERE <expr>`, `COUNT <expr>`, `COUNT ALL`, `COUNT DELETED`, `COUNT NOT DELETED`, `COUNT !DELETED`, and normalizes the predicate form before scanning -- a strict superset of `SQL`'s surface except for `VERBOSE` per-row tracing and the bare-predicate listing mode. **AND THE TWO DISAGREE, WHICH IS THE PART THAT MATTERS.** `COUNT` treats persistent `SET FILTER` and `SET DELETED` as part of the LOGICAL ROWSET (AIF-123, 2026-08-24) and selects through the shared `cli::scan::collect_selected_recnos` path that `cmd_delete.cpp` and `cmd_recall.cpp` also use. `cmd_sql.cpp` uses NONE of it: it declares a PRIVATE `DelMode` enum with its own `include_row()` deleted-flag policy and walks the table with a raw `do { ... } while (A.skip(+1) && A.readCurrent())`, and the string `FILTER` does not appear in the file. **So `SQL COUNT FOR <x>` and `COUNT FOR <x>` can return DIFFERENT NUMBERS over the same table whenever a filter is active or `SET DELETED` is off, and neither reports that it differs.** That is a fourth private declaration of "which rows are in scope", the same defect shape this house records for field-name normalizers. **RETIREMENT IS THEREFORE BACK ON, for a stronger reason than the one it was filed under.** The 2026-07-29 rationale (name confusion with SQLSEL) really was discharged by the redirect guard; the live reason is that `SQL` is a SECOND, WEAKER, DIVERGENT IMPLEMENTATION OF `COUNT`. Owner ruling owed on: retire outright, or keep only `VERBOSE`/listing behaviour by folding it into `COUNT` first. Either way `dottalkpp_non_destructive_smoke.dts:138` (`SQL HELP`) moves in the same change set **CLOSED 2026-09-04 BY THE OWNER'S RULING AND THE COMMIT THAT CARRIES IT.** Owner: "fold verbose and listing into count and reserve SQL command name for other use." The fold landed -- `COUNT LIST` and `COUNT VERBOSE` on `cli::scan::collect_selected_recnos` -- and `cmd_sql.cpp` is now a reserved-name responder that answers with direction, accepts any argument, needs no open table and moves no cursor. So this row's own question, "is the 2026-07-29 retirement still wanted at all", is answered YES ON THE STRONGER GROUND THE ROW ITSELF NAMES: not the name confusion, but the second divergent declaration of which rows are in scope. `dottalkpp_non_destructive_smoke.dts:138` (`SQL HELP`) did NOT have to move after all -- the reserved responder takes any argument -- and NONDESTRUCTIVE is green on the landing build. **ONE OF TWO COPIES.** `cmd_sql_select.cpp`'s compat scan keeps its own `DelMode` at :144 and its own raw walk at :572-613 with zero uses of the shared selector, so the divergent-scope defect this row finally named is HALF closed. That half is a separate owner ruling: SQLSEL is a `supported` surface and removing part of it is not a maintenance edit. **CLOSED 2026-09-10 BY THE OWNER'S RULING AND THE COMMIT THAT CARRIES IT.** The second copy is gone. `src/cli/cmd_sql_select.cpp` fell from 618 lines to 225: the private `enum class DelMode`, `static Opts parse_opts`, `extract_field_names`, the `STok`/`stok` tokenizer, `Clause`/`parse_simple_chain`/`eval_clause`/`eval_chain`, `up()`, the `compile_where` forward declaration and the entire raw-walk body were deleted, so the file now holds exactly one path -- usage, then `sqlsel::try_execute_statement`, then a corrective error. SQLSEL therefore has ONE answer to "which rows are in scope", the statement engine's, and the fourth private declaration of scope this row named is now fully closed. **RETIREMENT, NOT FOLD.** `COUNT` already carries the predicate job -- `COUNT FOR <expr>`, `COUNT LIST`, `COUNT VERBOSE` on `cli::scan::collect_selected_recnos` -- so nothing was left to move; the corrective error names COUNT and says why the old form is gone. A symbol census before deletion confirmed every removed name was reachable only from the legacy region, and a tree-wide grep confirmed nothing uses the bare-predicate form: every `SQLSEL` line in the tree carries a `FROM`, is a comment, or is `SQLSEL HELP`. **RUNTIME-PROVEN 2026-09-10** against a fresh `datarun` on the landing build: `SQLSEL LNAME = "SMITH"` printed the five-line retirement message verbatim; `SQLSEL HELP` printed the amended usage notes inside NONDESTRUCTIVE; `SQLSEL_INNER_JOIN` reported PASS (4/4 row sets equal SQLite, cursors 2/2, refusals 3/3, access paths 4/4); NONDESTRUCTIVE green. **TWO CONTRACT FIELDS CHANGED ON THE AUTHOR'S JUDGMENT AND FLAGGED FOR REVIEW:** `noargs` from `scan/report` to `corrective-error`, and `requires_open_table` from `yes except usage` to `no; a statement names tables already open in the workspace` -- both because the behaviour they described is exactly what was retired. `review-needed`. |
| Product name (SQLTalk?) | P6 | **CLOSED BY R19, 2026-07-29.** The owner ruled the product name is `SQLsel` -- capital SQL, lowercase sel; no new name, no "SQLTalk"; the working name IS the product name. `SQLSEL` remains the CLI verb as typed (commands render uppercase by convention); `SQLsel` is the brand form for manuals, HELP prose, website and curriculum. R19 states in its own text that it closes the last open P6 question. R16, written the same day, lists the product name as still open and was superseded by R19 hours later -- which is how this row kept its "owner's call" cell through the 2026-09-04 sweep. |
| OQ-14 verb redundancy: why `SQLSEL SELECT`? | grammar surface + docs-wide | **RULED (owner, 2026-08-08): `SELECT` is OPTIONAL (soft landing) -- implemented in `src/cli/sqlsel_statement.cpp` (dispatch keys off top-level FROM; a leading `SELECT` is consumed if present). USAGE updated. ~~Build + `REGRESSION SQLSEL_SELECT_V1` (add a bare-form case) owed -- sandbox cannot build.~~ **BOTH DISCHARGED; MEASURED 2026-09-04.** The bare form is exercised at `dottalkpp/data/scripts/sqlsel_select_v1_regression.dts:140` (`SQLSEL S.SID,S.LNAME FROM SQLSTU AS S WHERE ... ORDER BY ...`, no inner `SELECT`) and it is not merely executed: `src/cli/cmd_regression.cpp:1451` pairs marker set `SQLSEL-S14` with oracle set `SQLSEL-O14`, so the bare form is machine-compared against SQLite like every other case in that spec. The "sandbox cannot build" clause was ALSO false by the time it mattered -- see `CLAUDE.md`, which corrected that ceiling on 2026-08-25 after four agents re-derived it.** Original rationale: **drop the redundant inner `SELECT`.** `SQLSEL` IS the select verb (the home SQL brand); `SQLSEL SELECT <list> FROM` starts a statement with two select verbs. We never write `foxpro select` or `sqlite select` -- a dialect names its verb once -- so `sqlsel select` is redundant and half-undoes the confusion SQLSEL was coined to remove. Canonical becomes `SQLSEL <select-list> FROM <table> [WHERE][ORDER BY][LIMIT]`. Source: `src/cli/sqlsel_statement.cpp:150` requires the inner `SELECT`, USAGE at `:132-135` documents it. Owner leans clean break (no live scripts depend on it) vs a one-release optional-keyword soft landing. Doc-wide consequence: everywhere, differentiate xBase `SELECT <area>` (`cmd_select.cpp`, work-area switch) from `SQLSEL` (SQL query). Full note: `SQLSEL_VERB_REDUNDANCY_DESIGN_NOTE_V1.md` |

## 6. Registration state

- `coordination/aif/AIF-074.claim` -- applied with this charter.
- Intake row AIF-074 -- applied to `AI_INTERACTION_INTAKE_QUEUE_V1.md` with this charter.
- `labtalk/registries/ai_runs.yaml` RUN row -- see the AIF-074 registry-additions file;
  apply with care, the file may carry other in-flight modifications.
- `labtalk/registries/projects.yaml` promotion -- **APPLIED 2026-09-10 on the owner's
  ruling.** `project.x64base.sqlsel`, `kind: pdlc_project`, parent and upstream authority
  `project.x64base.runtime`, `related_aifs: [AIF-074, AIF-159]`. Every field name used is
  one already in service elsewhere in that registry: the AIF link is spelled three
  different ways across existing rows (`related_aifs:`, a bare `aifs:`, and AIF numbers
  used AS lane names), and adding a fourth spelling to complain about three would be the
  defect this house keeps recording. `owning_lifecycle` carries the governing SDLC and
  `sdlc_lane` the phase actually open (publication, P6); the split described in Sec. 1 --
  P0-P5 under the DotTalk++ SDLC, P6 as PDLC gated on it -- does not fit in two scalar
  fields and is stated in the row's notes instead of being flattened into one.
- `docs/agents/CURRENT_TARGET.md` -- NOT modified by this lane; AIF-072 remains the named
  next target. This lane runs beside it by owner direction, stated here per the
  closeout-updates-startup rule rather than silently.

## 7. Provenance

This charter distills the AIF-073/074 record: 8 analysis documents, 2 tools (one run
clean tree-wide across 201 contract-carrying files), 13 owner rulings, an 8/8 measured
consumption/correction pattern (reframed under PDLC by owner correction: investigation IS
the analyze phase), and an implementation plan in which exactly one component -- the
statement parser -- is `searched-and-absent`; everything else consumes. Evidence tier at
charter time was source_defined throughout; Sec. 8 records the first runtime evidence.

## 8. Runtime evidence log (post-charter)

**2026-07-29, harness runs 1-2** (`rdb_truth_proof_v1/v2.dts` + scorer, operator-run;
transcripts `rdb_truth_transcript*.txt`, reports `rdb_truth_report*.json` at repo root;
full record: `G0_RUN1_EVIDENCE_RECORD_V1_20260729.md` in the AIF-074 package):

- Run 1 = fixture-failure run, correctly voided by its own reading rule. Yield: SQLite
  oracle proven end-to-end; RT-02 found (bare booleans stringify empty in the `?` path;
  comparisons render `.T./.F.`); RT-01 raised and then RESOLVED AGAINST THE HARNESS --
  bare `USE` opens into the CURRENT area (`cmd_use.cpp:504,563`), classic xBase; not an
  engine defect. Correction #8 in the pattern ledger, self-caught. Doc-gap candidate:
  one readiness-rules line stating the semantics.
- Run 2 (v2: SELECT 1..5 before each USE; comparisons-only markers) = **clean
  confirmation run: PASS exit 0; 11/11 Tier A, 4/4 derived, 7/7 oracle blocks.**
  Findings RDB-01, -02, -03, -04, -05(A/B/C), -07, -10, -12 promoted from
  source_defined to **runtime_observed**; RDB-14 self-relation survival observed.
  Two scorer defects found+fixed by runtime (prompt-prefix strip; stacked prompt dots
  from silent lines).
- RDB-10 hand check over-delivered: `TUPLE ALLTRIM(f)` emitted empty values -- the
  projection expression was never evaluated. Third sighting of the two-evaluators
  defect; consolidated under R12 as P1.6.
- **Gate status: G0 harness/oracle component proven; G0 itself remains OPEN** pending
  P0.1-P0.3 code work (an earlier "G0 green" wording was corrected by the adversarial
  pass, AP-4).

**2026-07-29, later same day: GATE G0 CLOSED -- GREEN.** Evidence:

- P0.1 applied+committed (a401c1470): 8 early-SQL contracts supported -> experimental.
  `contract_parser_gate.py --union` PASS post-demotion (canonical invocation is --union;
  per-file mode false-positives on cross-file dispatch).
  CORRECTED (owner, same day): the flip IS the whole action; publication state
  (HELP/META/manual de-advertisement) propagates and is verified at the NEXT
  documentation full-stack push by that pipeline's own gates. The operator HELP
  spot-check originally cited here was weak evidence (live help store not yet
  re-harvested) and was unnecessary. Doctrine adopted for the lane: verification
  proportional to change class -- contract flips: commit gates + next docflush;
  dead-code deletion: build green; shared-path code changes: targeted or full
  regression (REGRESSION ALL here was warranted by P0.2, not P0.1).
- P0.3 applied+committed (same commit): 3 dead AliasRegistry headers + orphan
  command_join_alias.cpp removed (zero includers/references, verified).
- P0.2 applied+committed (12269891e): cli::workarea_util consolidation, REL re-pointed,
  net -36 lines; g++ -fsyntax-only clean on all 4 TUs pre-handoff.
- P0.4 done (harness runs 1-2, Sec. above).
- Operator evidence: MSVC Release build green; **REGRESSION ALL green** (NONDESTRUCTIVE,
  INDEX_X32, INDEX_X64, X64_METRICS, LANGUAGE, DOTSCRIPT_EXPR, DOTSCRIPT_PARITY, LEXING
  -- every self-asserting marker .T./PASS), exercising the consolidated paths directly
  (by-name SELECT, REL LIST/REFRESH). Normalization guards: 0 guarded phantoms, no
  fail-lane findings, both commits.
- workarea_util contracts flipped experimental -> supported per the flip-at-green-gate
  rule (the flip is this gate's publish action).

Phase P0 is CLOSED. Next: P1 (engine seams), opening with P1.1 PRIMARY/UNIQUE KEY
metadata; owner rulings OQ-2 (blank-vs-NULL) blocks P1.2.

**Adversarial pass on the plan of record** (task-17 discipline, 2026-07-29): plan
structure survived; 6 corrections (2 substantive: a cited regression filename that does
not exist -- G5 respecified against `commit_rollback_test.dts` + the pinocchio WAL phase
proofs -- and the AP-4 gate overclaim). Full appendix in the plan document.

**2026-09-03, evaluator repair + P4.1 G4a:** the old P4.0b block was re-read
against a freshly built `22a51e24 dirty` runtime before code moved. It was real:
TupleRow function calls errored and the shared unknown-field/type-mismatch cases
still returned silent false answers. The gate was therefore repaired, not waived.

- `EVALDIFF` now reports `VERDICT-PARITY` for every valid corpus predicate,
  including `EMPTY`, `ALLTRIM`, `UPPER`, `SUBSTR`, `DTOS`, `CTOD`, logical values,
  and `DELETED()`. Unknown field, numeric-vs-nonnumeric literal, malformed paren,
  and trailing-input controls report `PARITY-ON-FAILURE` on all four rows.
- `REGRESSION EVALDIFF` no longer treats parity as correctness. Its attached
  validator requires the exact ordered 22-case predicate and truth/error vector
  (17 valid, 5 fail-closed), both cursor guards, and the usage evidence. A
  mutation from `NVAL = 12.5` to `NVAL = 13.5` was observed to print case-3
  `FAIL` and leave canonical invalid-argument status; restoration printed
  `PASS -- 22/22` and success.
- SQLsel single-table `WHERE` moved from the `DbArea` evaluator to a committed-truth
  TupleRow. `REGRESSION SQLSEL_SELECT_V1` now machine-compares eleven separately
  marked row sets with SQLite and requires three cursor guards, eight corrective
  refusals, two LIMIT-honesty reports, and four sort-path reports. Changing only
  SQLite's BAKER row to MUTANT produced row-mismatch `FAIL` and canonical
  invalid-argument status; restoration printed `PASS -- 11/11` and success.
- `REGRESSION SQLSEL_INNER_JOIN` is registered and ran with an executable
  transcript validator. Four marked SQLsel row sets matched four marked SQLite
  row sets in values, order, and counts; both cursor guards, three corrective
  refusals, and four nested-loop path reports were present. The validator printed
  `PASS -- 4/4` on the intact fixture. Changing only SQLite's `CS101` row to
  `MUTANT` made the same registered run print `FAIL -- SQLSEL-J1-J2 vs SQLSEL-O1
  row mismatch`; the fixture was then restored and re-run green. Both throwaway
  tables erased, and the L3 catalog isolation arms stayed green before and after.
- Statement spelling is covered on both sides of R14: the JOIN fixture uses the
  canonical `SQLSEL <list> FROM ...` form and one joined-WHERE arm uses the
  optional compatibility spelling `SQLSEL SELECT <list> FROM ...`; the existing
  single-table S14 arm now uses the canonical spelling.
- The registry edit and every newly registered fixture are one atomic landing
  unit. This is an OI-019 recurrence, not a new OI: a partial commit would list
  a regression a fresh clone cannot run.
- At least three intact qualifying runs over separate process starts printed the complete
  validator PASS and ended with canonical `ERROR_STATUS` success. A separate
  mutation run printed FAIL and ended with `ERROR_STATUS` error / invalid argument.
  This is a shallow explicit-run soak, not promotion. The 21-target CTest suite
  passed independently and does not include either explicit-run SQLsel DotScript.
- P4.1 is statement-scoped ad-hoc matching. It is not a walker over the declared
  REL graph and must not extend the "two walkers, one graph" claim. Website and
  publication surfaces remain unchanged until this local unit lands.

This evidence and implementation remain local to the development repository.
No push, main-tree promotion, website edit, or publication is claimed.

**2026-09-03, default-suite promotion soak (post-commit `dee7d060`):**

- The committed runtime was rebuilt and each of `SQLSEL_SELECT_V1`,
  `SQLSEL_INNER_JOIN`, and `EVALDIFF` passed again in a separate process with
  canonical success status: 11/11, 4/4, and 22/22 respectively.
- Corpus and registry inspection found the reason to promote rather than merely a
  count of green runs. Before promotion, `REGRESSION ALL` reached `SQLSEL HELP`
  through NONDESTRUCTIVE but executed no SQLsel statement. No default spec
  executed SQL-syntax JOIN or compared the classic and TupleRow evaluators.
- All three entries were promoted together because they protect the statement
  surface, its shared evaluator seam, and its first relational widening. Two
  full-suite process starts on the promoting build ran all three validators in
  declared order. Both ended with success; the L3 isolation arm read production
  catalog high-water and bottom row unchanged before and after.
- The cost is four short-lived SANDBOX DBFs per suite run (`SQLSTU`, `SQLJSTU`,
  `SQLJENR`, `EVALDIFF`), all erased by their fixtures, and zero workspace-catalog
  rows. Adjacent local full-suite runs measured 5.83 seconds before promotion and
  6.07 seconds after promotion, a one-sample increment of about 0.24 seconds rather
  than a benchmark.
- Promotion changes regression reachability only. It does not widen SQLsel syntax,
  alter evaluator semantics, push `development`, promote to `main`, or publish the
  website.

**2026-09-03, P4.2 index-assisted inner JOIN:**

- SQLsel now selects the CDX path only when the inner ON field is the attached
  manager's active tag. It uses the shared `IndexManager` API, not raw LMDB state,
  and does not change the user's active tag to manufacture an optimization.
- Each outer row becomes one range-seek probe. Duplicate keys are consumed until
  the cursor leaves the exact base key, which preserves J2's two enrollments for
  one student. Every candidate is read from the DBF, checked for deletion, and
  re-compared with the same typed ON equality before it can enter the result.
- The scan path remains executable in the same fixture: J1/J3 run with the SID
  tag active; the fixture then clears the order and J4/J5 run by nested loop. All
  four SQLsel row sets matched SQLite, both cursor guards passed, and the path
  report read `CDX seek 2, scan 2`.
- Mutation proof targeted the new gate rather than the row oracle. Disabling the
  active tag made all four queries scan; row values still matched SQLite, but the
  validator rejected `0 CDX seek, 4 nested-loop scan` and set canonical invalid-
  argument status. Restoring the tag returned the intact fixture to green.
- Boundaries are explicit: P4.2 accelerates only an already-active CDX tag on the
  inner field. It does not choose join order, auto-activate another tag, use CNX,
  or add a cost model. Those are later optimizer decisions, not hidden behavior.

**2026-09-03, adversarial regression expansion (candidate evidence):**

- `SQLSEL_BUFFER_VIS` no longer depends on a prose read rule. Its attached
  validator compares five committed-truth SQLsel blocks with SQLite across a
  dirty buffer, rollback, and commit; it also pins the dirty TupleRow preview
  before and after SQLsel and requires three cursor-restoration markers.
- The intact buffer fixture passed `5/5` oracle pairs, `2/2` dirty previews, and
  `3/3` cursor guards. Changing only SQLite's post-commit value to `HIST` made
  the validator reject the S4/O4 block while showing SQLsel's `MATH` row against
  the mutated oracle's `HIST`; restoration returned the exact fixture to green.
- `SQLSEL_JOIN_EDGES` adds duplicate numeric keys, unmatched rows, deleted rows
  on both sides under `SET DELETED OFF`, character keys that collide after CDX
  normalization (`aa`/`AA`, `Bb`/`BB`), and an active wrong-tag fallback. Four
  SQLsel result blocks match SQLite, four cursors are restored, and four invalid
  JOIN shapes must be refused with their exact corrective messages.
- Its access-path gate pins composition and work, not merely report count: two
  CDX seeks, two nested-loop scans, zero hybrid reports, with exact probe and
  candidate counts. Activating the wrong tag for one indexed arm preserved all
  four row sets but changed the composition to one seek and three scans; the
  validator rejected that run. Restoring the intended tag returned `4/4` oracle
  parity and the exact `2/2/0` access composition.
- An initial cursor assertion incorrectly asked the classic field reader to see
  an uncommitted table-buffer overlay. The fixture was corrected to use TupleRow
  as the overlay authority, repeated after SQLsel, while cursor restoration is
  asserted independently against committed identity. No product defect is
  claimed from that discarded assertion.
- Both scripts remain explicit-run candidates pending independent review and
  soak. This evidence does not widen SQLsel syntax or semantics and does not
  claim a push, main-tree promotion, or website publication.

**2026-09-03, SQLsel JOIN statement read transaction (candidate evidence):**

- A successful two-table JOIN now holds x64base table locks on both source DBFs
  from before the first record/count read until after the supported house
  `WorkAreaCursorRestore` has restored the open work-area cursors. Locks are
  acquired without waiting in canonical normalized-path order, so reversed
  statement order cannot create an AB-BA wait. A table lock already owned by
  the caller is borrowed and remains owned after SQLsel exits.
- The shared x64base sidecar layer was tightened at the seam this exposed. Lock
  files are now published with atomic create (`CREATE_NEW` on Windows,
  `O_CREAT|O_EXCL` on POSIX), rather than an `exists()` plus truncating-open
  race. Table and record locks use a two-sided handshake: a table fence rejects
  an older foreign record lock after publication, while a record writer checks
  for a foreign table fence both before and after publishing its record lock.
  Unknown/unreadable ownership fails closed, and only provably stale locks are
  reclaimed.
- The native `dottalkpp_lock_protocol_test` passed six arms over real X64
  `DbArea` objects and real sidecars: clean ownership, live foreign record
  contention plus rollback, unreadable-owner refusal with evidence preserved,
  reverse table-to-record exclusion, same-owner re-entry, and sixteen rounds of
  synchronized two-process atomic publication. The last arm requires exactly
  one winner and verifies that winner's owner token while the sidecar is held.
  A check-then-overwrite mutation made both children report `WIN` in every round
  and turned the test red. AIF-150 records this cross-cutting lock finding apart
  from the SQLsel feature that exposed it.
- `REGRESSION SQLSEL_JOIN_EDGES` passed four SQLite row-oracle pairs, four cursor
  guards, four corrective refusals, four read-transaction reports, caller-lock
  preservation, and the exact two-CDX/two-scan access composition. One numeric
  statement reverses its FROM/JOIN order while the reported lock order remains
  `SQLJNL -> SQLJNR`; this makes canonical acquisition observable rather than
  an implementation-only claim.
- A statement-order mutation left all four JOIN row sets and access paths
  correct, but changed the reversed numeric report to `SQLJNR -> SQLJNL`. The
  validator rejected the run with `FAIL -- expected 4 canonical read
  transactions (2 numeric, 2 character)`. Restoring canonical path sorting
  returned the intact fixture to green.
- A real two-process DotTalk++ probe supplied the contention evidence the
  one-process fixture cannot manufacture. Process A opened `SQLTXL` and issued
  `LOCK TABLE`. Process B opened `SQLTXL` and `SQLTXR`; its JOIN refused before
  producing a path or result with `SQLSEL: INNER JOIN read transaction refused
  -- SQLTXL: lock exists.` After process A issued `UNLOCK TABLE`, a fresh process
  ran the same JOIN and returned exactly `LEFT | RIGHT`, one row, under a
  `SQLTXL -> SQLTXR` fence. Both temporary X64 tables then erased cleanly.
- Boundary: this is a cooperative, exclusive, statement-duration read fence for
  the current read-only two-table JOIN. It is not MVCC, snapshot history, joined
  DML, rollback across tables, or the existing `COMMIT ALL` path (which remains
  explicitly non-atomic). Other writers must use the x64base lock protocol for
  the fence to protect them. Same-process ownership is intentionally re-entrant;
  the current DotTalk++ command runtime is single-threaded.

**2026-09-03, P4.3 LEFT JOIN (candidate evidence):**

- `TupleRow` now carries an optional aligned `TupleCellKind` vector. Existing
  producers default to `Present`; new tuple construction records it explicitly.
  `ProducedAbsent` is a distinct carrier state, and `render_tuple_cell()` is the
  single display seam for it. This implements R29's kind-tag and one-renderer
  readiness without claiming stored NULL or three-valued logic.
- LEFT JOIN extends each non-deleted outer row that has no non-deleted ON match.
  The extension uses no fabricated right-side DBF bytes. Projection and ORDER BY
  ask the shared renderer for the cell text, and every LEFT statement prints the
  number of extended rows independently of the marker.
- `REGRESSION SQLSEL_LEFT_JOIN` passed four SQLite oracle pairs: projection and
  COUNT(*) through CDX seek, then the same two through nested-loop scan. The
  fixture includes duplicate keys, an unmatched key, a deleted outer row, a
  deleted-only right match, a genuine blank right value, and a matched right
  value whose stored text is literally `<UNMATCHED>`. SQLite maps NULL with
  `COALESCE` in the oracle, so the equivalence is explicit.
- The validator also required four exact `left-extended 2` reports, 2 seek and
  2 scan paths with no hybrid, four canonical read fences, two cursor guards,
  caller-owned FLOCK preservation, and the exact P4.3 LEFT-WHERE refusal. Mutating
  only SQLite's final outer label from `L6` to `L6X` produced a row-mismatch FAIL;
  restoring the fixture returned the same build to green.
- LEFT JOIN plus WHERE is deliberately refused. The expression AST currently
  returns bool, so treating produced absence as either a DBF blank or the marker
  text would make NOT/composed predicates silently disagree with SQL UNKNOWN.
  P4.3 ships the row-production and display contract; WHERE over an outer join
  waits for the already-shaped predicate enum to gain UNKNOWN.

**2026-09-03, P4.4 RIGHT / FULL / CROSS JOIN (candidate evidence):**

- RIGHT and FULL track matches by physical right record number. After the
  matched-row pass, one non-deleted right-side sweep emits each still-unmatched
  row with produced-absent left cells. FULL also retains P4.3's unmatched-left
  production. Both sides render through the same `TupleCellKind` seam and the
  same `<UNMATCHED>` marker; no alternate NULL-like representation was added.
- CROSS takes no ON clause and uses the nested-loop scan deliberately. RIGHT,
  FULL, and CROSS apply joined-TupleRow WHERE with SQL TRUE/FALSE/UNKNOWN after
  outer extension.
- `REGRESSION SQLSEL_JOIN_FAMILY` passed fourteen SQLite comparisons as row
  multisets: RIGHT projection/count/outer-WHERE by CDX and scan, FULL
  projection/count/outer-WHERE by CDX and scan, and CROSS filtered projection
  plus Cartesian count. The fixture
  proves duplicate multiplication, absence from both sides, deleted-row
  exclusion, a genuine blank, a stored `<UNMATCHED>` value, and 30 live CROSS
  pairs. SQLite `COALESCE` maps NULL to the marker explicitly.
- The validator separately required RIGHT 3 seek/3 scan, FULL 3 seek/3 scan,
  CROSS 2 scan, zero hybrid paths, fourteen canonical two-table fences, eighteen
  exact extension reports, two cursor guards, caller FLOCK preservation, and
  three exact refusal messages. Changing only SQLite's right-only `R4_ONLY` value to
  `R4_MUTATED` produced a named row-multiset FAIL; restoring it returned green.
- Existing `SQLSEL_LEFT_JOIN`, `SQLSEL_JOIN_EDGES`, `SQLSEL_INNER_JOIN`,
  `SQLSEL_SELECT_V1`, and `EVALDIFF` validators all remained green. The Release
  CTest suite passed 22/22.
- Source resolution remains statement-scoped over process-wide open work areas.
  This phase adds no workspace qualifier, does not consult the workspace graph,
  and does not define duplicate logical names across concurrently open
  workspaces. Cross-workspace SQLsel is therefore not claimed by P4.4.

**2026-09-03, P6 user-manual draft:**

- `docs/manuals/user/sqlsel.md` is the first SQLsel-owned user chapter. It
  describes current behavior as a workflow and keeps future algebra visibly
  separate from implemented grammar.
- The chapter carries the required side-by-side SQLsel versus REL/RelTalk
  comparison, and it distinguishes statement SQLsel from the legacy
  current-area predicate scan.
- A live shipped-data probe rejected the harvested `E.COURSE` example because
  `ENROLL` owns `CLS_ID`. The source usage contract was corrected, and the
  replacement INNER JOIN ran over the shipped x64 tables while preserving both
  source cursors.
- A clean `dottalkpp` Release target at feature commit `6df5592df` passed all
  seven named SQLsel/evaluator validators: 11 SELECT oracle pairs, 4 INNER
  pairs, 4 adversarial JOIN pairs, 4 LEFT pairs, 10 RIGHT/FULL/CROSS pairs, 5
  buffer-visibility pairs, and 22 exact evaluator cases.
- The chapter is `DRAFT` and development-scoped. No HELP DBF mutation,
  developer-manual regeneration, LabTalk lesson, main-tree promotion, website
  edit, or public publication is claimed by this phase.

The P4.4 implementation and closeout are pushed to `origin/development` through
`e1217dc8c`. The P6 manual commit `6df5592df` is local and review-needed at this
recording point. No main-tree promotion or public publication is claimed.

**2026-09-03, complete algebra + typed DML integration candidate:**

- SQLsel now builds as its own `sqlsel` library and dogfoods typed TupleRows for
  selection, projection, joins, set operations, aggregates, subqueries, and DML
  evaluation. Types, field width/decimals, produced absence, and source fragments
  stay attached to the row carrier.
- The completed relational surface includes DISTINCT and all four set operators;
  GROUP BY/HAVING with COUNT/SUM/AVG/MIN/MAX; scalar, IN/NOT IN, EXISTS/NOT
  EXISTS and correlated subqueries; expression projection; self/composite joins;
  multi-column ordering; and INNER/LEFT/CROSS chains. RIGHT/FULL remain supported
  two-table forms. The focused family is 14 registered specs and 109 compared
  result sets or exact evaluator cases, all green on the native build.
- SQLsel DML does not invent a storage path. INSERT becomes the existing
  `appendBlank()` at COMMIT; UPDATE shares REPLACE's type-normalization gate;
  DELETE stages the existing delete flag. All three flow through TableBuffer,
  TBJ1 WAL, owner-aware FLOCK, index maintenance, and house COMMIT/ROLLBACK.
- Explicit SQL transactions require SQL mode and are atomic for one target
  table. Later DML reads its own buffered inserts/updates/deletes; SELECT remains
  a committed-truth surface until COMMIT. A second target table, stored NULL,
  and memo-field DML refuse because no cross-store atomicity is claimed.
- SQLsel table names now resolve only among areas in the current workspace. A
  two-workspace fixture opens duplicate table names with different typed values
  and proves SELECT, JOIN, UPDATE, and cursor restoration against SQLite. A
  hidden second process-wide lookup in the tuple projection path was caught by
  the first run and removed by passing the resolved area slot forward.
- `SQLSEL_DML` passed 6/6 and `SQLSEL_WORKSPACE` passed 4/4 under both MSVC and
  GCC/WSL. Independent oracle-row mutations made each validator fail before the
  fixtures were restored. Native CTest passed 22/22.
- The WSL run found that the shared L3 catalog-isolation arm used Windows path
  separators and printed its detector false while the command still returned
  success. Its scratch paths are now portable, and the six-marker read rule is
  executable in `cmd_regression.cpp`. A deliberate false-marker mutation
  produced `L3 CATALOG ISOLATION: FAIL` plus canonical invalid-argument status;
  restoration produced 6/6 PASS and success on Windows and WSL.
- The user manual, runtime usage text, source usage contract, SQL cross-reference,
  and this phase register now describe the implemented runtime. Generated HELP
  DBFs and public-site publication remain a later, deliberate documentation pass.

This unit landed in `e7d6ef130` and was pushed to `origin/development`. It is
not a promotion to `main`; public-site publication remains a separate surface.

**2026-09-03, default-suite promotion:**

- `SQLSEL_BUFFER_VIS`, `SQLSEL_JOIN_EDGES`, `SQLSEL_LEFT_JOIN`, and
  `SQLSEL_JOIN_FAMILY` moved from explicit-only to the default suite. The suite
  now executes the committed-truth buffer boundary, adversarial access-path and
  lock cases, produced absence plus SQL UNKNOWN, and RIGHT/FULL/CROSS semantics
  on every default run.
- The promotion sweep found five ignored `.cdx.meta` files left by the JOIN
  fixtures. `ERASE TABLE` enumerated `.cdx` and its LMDB directory but omitted
  the adjacent metadata file. ERASE now includes it, and the four JOIN
  validators fail closed on cleanup counts 1/1, 2/2, 1/1, and 1/1. Disabling
  the repair made INNER JOIN fail on the surviving path and set invalid argument.
- Three post-repair fresh-process `REGRESSION ALL` runs each executed 26 default
  specs. Every promoted validator passed: 5/5 buffer row sets, 4/4 edge row
  sets, 7/7 LEFT row sets, and 14/14 RIGHT/FULL/CROSS row multisets. Both L3
  catalog-isolation brackets passed 6/6 before and after the suite, with no
  gated failure line. Filesystem readback found all five metadata files absent.
- The complete runs took 11.60, 12.29, and 11.42 seconds including launcher
  overhead. Native CTest passed 22/22. The maintained WSL/GCC build linked and
  its fresh 26-spec default run produced the same validator and cleanup counts.
  The four fixtures mutate only self-erasing SANDBOX data and mint no workspace
  catalog rows, so the added coverage has no durable catalog cost.
- Durable proof details, transcript hashes, exact validator summaries, and the
  coverage rationale are in
  `docs/maintenance/SQLSEL_DEFAULT_SUITE_PROMOTION_PROOF_2026-09-03.md`.

## AIF-177 coworker finding and carrier extraction (2026-12-02)

Owner authorized Codex to reconcile Claude's SQLsel/ODBC handoff, validate the
CLI first, reproduce handoff section 5.2, and start extraction. Full CLI rebuild
and Curated Suite passed 39/39; the same 18 SQLSEL specs passed before/after the
shared typed carrier relocation. No parser or execution behavior changed.

The autocommit continuation concern is now runtime-observed locally: a real
BEFORE-trigger commit refusal leaves the intentional retained scope; a SECOND
implicit UPDATE silently stages into it instead of committing or being refused.
The positive control commits that same second UPDATE. Existing trigger-veto
recovery/cleanup passes. tools/odbc/check_autocommit_failure.py returns FAIL for
the added probe; this is an open SQLsel defect, not a fixed driver behavior.
Do not discard retained changes as a shortcut fix. A failed implicit-scope
policy must preserve the existing explicit retry/rollback behavior.

WHAT_CHANGED: include/sqlsel typed carriers, CLI forwarding includes, an added
  two-pass trigger probe and grader; no DML execution change.
WHOSE_AREA: SQLsel AIF-074/AIF-159; trigger test AIF-087; consumer AIF-177.
AUTHORIZATION: Derald's 2026-12-02 permission and ordered handoff instructions.
VERIFY_OR_UNDO: See SESSION_CLOSEOUT_ODBC_SQLSEL_EXTRACTION_2026-12-02.md
  in this directory for exact proof/replay and scoped ownership. New work remains
  included in the authorized local commit. The earlier ODBC connection package is commit 7c8925620.
