# x64base SET formatting settings -- scoping and adopted plan V1

Status: **plan saved 2026-12-07; all nine rulings adopted (7 and 8 on
2026-12-07 after owner review); NOT implemented.** No engine
code changed. The owner said: "make this our plan and save it, do not
implement", then: "that buys me time to think through the implications,
especially around memos". Later the same day he decided 7 and 8: "memo width
is good default 50. accept memo error -- also the memowidth only applies to
x64 text memos, not objects and containers", and on Q7a: "as a setting that
applies to all flavors". Implementation waits for a separate owner go.
Lane: **AIF-182** (claim `coordination/aif/AIF-182.claim`).
Owner: `member.derald`. Author: `member.ai.claude` (Claude, project thread
"Implement SET DATE, CENTURY and formatting settings"). Date: 2026-12-07.
Baseline: `development` at `0fd77d74b`.
Settings in scope: SET DATE, SET CENTURY, SET DECIMALS, SET FIXED,
SET MEMOWIDTH, SET MEMOERROR (plus SET MARK TO as the SET DATE companion).

Origin: the website SET-pages pass (thread "Find major parts missing from the
manuals") found the six settings described but not working. The site now marks
them "accepted 2026-12-07, planned".

Evidence tiers per the Tier 1 seed: everything in section 1 is
`source-evidenced` (read in source at the baseline). Nothing here is
`runtime-proven`; the Linux device VM could not run the WSL binary (glibc too
old), so runtime measurement happens on the Windows host via `datarun.ps1`.

---

## 1. What the tree does today (measured at 0fd77d74b)

1. **No SET arm exists for any of the six.** `src/cli/cmd_set.cpp` has no
   branch for DATE, CENTURY, DECIMALS, FIXED, MEMOWIDTH or MEMOERROR; they fall
   through to `print_set_usage()` at the end of `cmd_SET`. Typing
   `SET CENTURY ON` prints the SET usage text.
2. **Only unused fields exist.** `include/cli/settings.hpp`, section
   "Formatting": `century_on{false}`, `date_format = "MDY"`, `decimals{2}`,
   `fixed_on{false}`, `memo_width{50}`, `memo_error_on{true}`. No `.cpp` reads
   or writes any of them.
3. **`include/sessions.hpp` is an unused duplicate** of the same Settings
   struct; no translation unit includes it.
4. **Dates are YYYYMMDD everywhere.** `Date8` is a YYYYMMDD string
   (`src/cli/expr/date/date_utils.hpp`). `format_date8()` there is an identity
   placeholder whose comment says "later can apply SET DATE / SET CENTURY
   formatting". `cmd_calc.cpp` prints a Date value as the raw number
   (`std::to_string(ev.as_date8())`). LIST and DISPLAY show the stored bytes.
5. **DTOC/CTOD.** `dt_dtoc` (`src/cli/expr/fn_date.cpp`) returns YYYYMMDD by
   default; house styles `DTOC(d,1)` = YYYY-MM-DD and `DTOC(d,2)` = YYYY/MM/DD.
   VFP's `DTOC(d,1)` is YYYYMMDD, so style 1 conflicts with VFP. `parse_ctod`
   accepts American M/D/YYYY plus ISO forms and does not read SET DATE.
   Tree scan: no `.dts`/`.prg` passes a second argument to DTOC, and no index
   expression uses DTOC.
6. **TRANSFORM exists** (`fn_string.cpp`, `dt_transform`); MLINE and MEMLINES
   do not exist.
7. **Numbers go through three formatters**: `cmd_calc.cpp format_number`
   (10 places, trailing zeros trimmed), `expr/fn_numeric.cpp format_number`
   (15 significant digits, trimmed), `cmd_aggs.cpp format_number_classic`.
   All use the classic locale (AIF-031, no grouping).
8. **MEMOERROR has no VFP counterpart.** It exists only in our Settings struct.

## 2. Rulings (owner 2026-12-07)

All nine adopted. 1-6 and 9 on first review; 7 and 8 after the owner's memo
review the same day (7 scoped to text memos in every flavor; objects and
containers excluded).

1. **Lane AIF-182**, registered with an intake row, a projects.yaml entry
   under `project.x64base.runtime`, a claim file, and this doc.
2. **Display only.** The settings change how values are shown and how text is
   read as a date. They never change stored bytes, index keys, DTOS(),
   COPY/EXPORT output (keeps today's formats), or the ODBC driver. ODBC returns
   typed SQL dates and numbers and the client formats them, so **ODBC is not
   affected**; any ODBC text conversion of a date stays ISO.
3. **SET DATE** takes the VFP names AMERICAN, ANSI, BRITISH, FRENCH, GERMAN,
   ITALIAN, JAPAN, TAIWAN, USA, MDY, DMY, YMD, plus `SET MARK TO` for the
   separator. LONG and SHORT (Windows locale) are left out for now. Default
   **AMERICAN**, as in VFP.
4. **SET CENTURY** ON | OFF | `TO n ROLLOVER y`. Default **ON** (VFP defaults
   OFF; 4-digit years are the post-Y2K standard). ROLLOVER governs how CTOD
   reads 2-digit years.
5. **Surfaces that follow SET DATE/CENTURY:** `?`/CALC, DISPLAY, LIST, BROWSE,
   DTOC(), CTOD(), TRANSFORM() of a date, and the SQLsel console result grid.
   CTOD always also accepts YYYY-MM-DD and YYYYMMDD. `DTOC(d,1)` becomes
   YYYYMMDD (VFP); the ISO dash form moves to new house style 3, and the
   function docs say so.
6. **DECIMALS / FIXED.** FIXED ON: every computed number shows exactly
   DECIMALS places. FIXED OFF (default): today's output unchanged. Field values
   always use the field's declared decimals. VFP's full rule (decimals carried
   through every expression value) is the platinum case and is out of scope
   unless the owner opens a pros/cons discussion. The three number formatters
   are unified behind one helper as part of this work.
7. **MEMOWIDTH** (default 50) is the wrap width when `?` and DISPLAY print a
   memo. **It applies to text memos in every table flavor (x64, dBASE `.dbt`,
   VFP `.fpt`) and never to memo objects or containers** (owner 2026-12-07);
   those keep their own rendering. It does not change LIST's one-line memo
   column. MLINE()/MEMLINES() do not exist; adding them is a separate item,
   not this lane. Q7a below is answered.
8. **MEMOERROR** gets one house meaning: ON (default) = an unreadable memo
   (refused `.dbt`, bad block) stops the command with an error; OFF = show the
   `<memo refused ...>` marker and carry on. Phase 0 measures today's behaviour
   and reports whether ON changes it before anything is built.
9. **Session-only**, like every other SET. `SET` status / DISPLAY STATUS list
   them. The unused duplicate Settings struct in `include/sessions.hpp` is
   removed.

**Answered question:**

- **Q7a.** Do text memos on dBASE/VFP tables (`.dbt`/`.fpt` M fields, read
  through the AIF-180 reader) also wrap at MEMOWIDTH? **Yes** (owner
  2026-12-07: "as a setting that applies to all flavors"). MEMOWIDTH is one
  console display-wrap setting for text memos in all flavors.

## 3. Phases (each waits for an owner go)

- **Phase 0** -- measure on the Windows host: count the regression baselines
  and manual proofs whose expected output changes when dates print as
  12/07/2026 instead of 20261207; measure today's unreadable-memo behaviour
  (ruling 8: does ON change it?). Report counts before re-blessing anything.
- **Phase 1** -- SET arms (DATE, MARK, CENTURY, DECIMALS, FIXED, MEMOWIDTH,
  MEMOERROR) with status display; one shared date formatter behind
  `format_date8()`; `?`, DTOC, CTOD, TRANSFORM.
- **Phase 2** -- LIST, DISPLAY, BROWSE, SQLsel console grid.
- **Phase 3** -- unified number formatter with DECIMALS/FIXED; MEMOWIDTH
  (text memos in all flavors, not objects or containers); MEMOERROR; remove
  `include/sessions.hpp`.

Each phase: a regression spec, Windows (MSVC) + WSL build check as the last
gate, and an owner-run commit block that starts with an empty-index check and
stages only this lane's files (the D:\code\ccode index is shared with Codex).

## 4. What this document does not claim

- Nothing is built or runtime-proven.
- The expected size of the baseline churn is a guess until Phase 0 measures it.
- Website text is owned by the manuals/website thread, not this lane.
