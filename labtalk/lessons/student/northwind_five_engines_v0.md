# Same Data, Same Question, Different Answer v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.northwind_five_engines

## Purpose

SQL is a standard, so the same question should get the same answer everywhere. Mostly it
does. In this lesson you ask five database engines the same 27 questions about Northwind,
Microsoft's sample trading company, and look closely at the few that differ.

## Setup

Follow "Try it" in `dottalkpp/data/systems/northwind/README.md`. You need x64base and Python;
SQLite comes with Python. DuckDB, PostgreSQL and SQL Server are optional. The answers SQL
Server gave are saved, so you can compare with it without installing it.

## Student Path

1. Run the comparison. Count the questions where every engine agrees.
2. Before you read the reasons, guess why each other question differs.
3. **Capital letters (N21).** Ask x64base and SQLite:

   ```text
   SELECT COUNT(*) FROM Customers WHERE City = 'london'
   ```

   One says 6, the other 0. Which would you want on a web shop's search page? And for a
   password?
4. **The last day (N24).** An order is stored with a time: 1997-12-31 00:00:00. SQLite keeps
   it as text. Why does BETWEEN '1997-01-01' AND '1997-12-31' lose two orders there? Rewrite
   the condition so that every engine agrees, then look at how N06 does it.
5. **Half a cent (N08 and N27).** A line costs 192.50 less 15 percent, which is 163.625.
   Work out the price to the cent by hand. Then see what each engine says in N08 and in N27.
   A discount of 0.15 cannot be stored exactly in floating point. What does that do to a
   price that ends in exactly half a cent?
6. **A to Z (N26).** Find Bolido Comidas preparadas (it has an accent on the first o) and
   B's Beverages in each engine's list. Who sorts by the bytes of the text, and who by the
   rules of a language?

## Expected Observations

- 19 of the 27 questions get the same answer from every engine.
- No engine lost a row or misread a value. Every difference comes from a rule: letter case,
  spaces, dates, missing values, sorting or rounding.
- SQL Server is the answer key because Northwind was written for it. That makes it the
  reference, not the truth: for N27, exact decimals give the price you worked out by hand.

## Questions

1. Which differences could cost a real company money?
2. Pick one difference and rewrite its SQL so that all five engines agree. Is the new wording
   still easy to read?
3. The checker calls a difference EXPLAINED only when it is exactly the one written down.
   Why not accept any difference on that question?

## Safety

The tester reads the Northwind tables and changes none of them. On SQL Server and PostgreSQL
it makes one scratch database, `x64base_northwind`, and drops it at the end.

## Proof Links

- `dottalkpp/data/systems/northwind/README.md`: results by engine, 2026-12-21
- `dottalkpp/data/systems/northwind/conformance/questions.py`: the questions and reasons
- Recipe `RCP.NORTHWIND.SQLSEL`

## Next Gate

A student who did not write it follows the lesson, and the results are copied to a reviewed
worksheet. Northwind: Copyright (c) Microsoft Corporation, MIT licence.
