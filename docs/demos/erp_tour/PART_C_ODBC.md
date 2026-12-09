# erp_tour Part C: the same data through ODBC (manual segment)

Status: MANUAL. Nothing grades this segment yet; the evidence that the driver
works is `REGRESSION RUN ODBC_DRIVER` (both flavors, Cascade oracle).
Last walked by hand: 2026-12-08 on Grimwood.

Say this first: the ODBC tools read a published read-only copy of the
Cascade data (`C:\ProgramData\x64base\odbc\sample`), not the shell's working
copy. Call it "the same data", not "one live store".

1. Access: open `cascade_erp_access.accdb` (linked to DSN `x64base_cascade`),
   open any Cascade table, then the trial-balance view.
2. SQL Server Management Studio, linked server `CASCADE_X64`, new query:

   ```sql
   SELECT SUM(j.Debit) AS debits, SUM(j.Credit) AS credits
   FROM OPENQUERY(CASCADE_X64, 'SELECT Debit, Credit FROM CASCADE_GL_Journal') j;
   ```

   Expected: debits 14794.750000 = credits 14794.750000.
   `SELECT * FROM OPENQUERY(CASCADE_X64, 'SELECT * FROM CASCADE_v_Trial_Balance')`
   returns 12 rows.
3. DBeaver: User DSN `x64base_cascade`, user name and password blank, browse
   the same tables.

Next step for this segment (not built): a PowerShell 7 x64 ODBC query that
checks the 14794.75 balance, so the trial-balance arm can be graded too.
