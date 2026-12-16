# DBeaver Enterprise 26.3 over the x64base ODBC driver (AIF-177), before and after

Captured by the owner on Grimwood, 2026-12-07 and 2026-12-08 PT, while bringing up DBeaver
against the Cascade ERP data. Filed 2026-12-13 PT by member.ai.claude.cowork (screenshot
harvest). DBeaver reaches the driver through its JDBC-ODBC bridge.

Before the fix (driver 0.3.3, nolmdb):

| File | Captured (PT) | What it shows |
|---|---|---|
| `dbeaver-01-hy000-connection-string-refused.png` | 12-07 14:10 | `[HY000]: Expected DRIVER and one DATABASE, or DSN, optionally ACCESS=READONLY|READWRITE; unknown options are refused` -- the driver refusing the extra options DBeaver put in the connection string. |
| `dbeaver-02-connection-test-98ms.png` | 12-07 14:17 | Connection test: Connected (98 ms), server "x64base experimental SQ 00.03.0003 nolmd", bridge x64base_odbc.dll 1.0.123. |
| `dbeaver-03-im001-loading-tables.png` | 12-07 14:18 | Loading tables fails: `[IM001]: [Microsoft][ODBC Driver Manager] Driver does not support this function` -- the SQLFetchScroll gap, fixed in 003e02ed5 (released in ODBC 0.3.4). |

After the fix:

| File | Captured (PT) | What it shows |
|---|---|---|
| `dbeaver-04-cascade-tables-primary-index.png` | 12-07 14:52 | The CASCADE_* tables listed; Indexes tab shows PRIMARY on ID. |
| `dbeaver-05-count-and-debit-credit-balance.png` | 12-07 15:17 | SQL editor: COUNT(*) over Items, Customers, GL_Journal and GL_Accounts, and `SELECT SUM(Debit), SUM(Credit) FROM CASCADE_GL_Journal` -> 14,794.75 and 14,794.75 (the journal balances). |
| `dbeaver-06-er-diagram-nolmdb.png` | 12-07 15:37 | ER diagram, 60 objects, both User DSNs (x64base_cascade_lmdb and x64base_cascade_nolmdb) in the navigator. |
| `dbeaver-07-er-diagram-lmdb.png` | 12-07 15:38 | Same diagram on the lmdb DSN. |
| `dbeaver-08-gl-accounts-grid-lmdb.png` | 12-08 16:18 | CASCADE_GL_Accounts data grid, 12 rows (Cash 1000 ... Manufacturing Overhead 5300), lmdb DSN, Ollama selected in DBeaver's AI panel. |

Redaction: these are application windows, kept whole. In `dbeaver-04` the DBeaver connection ID
field is blanked. Not filed: the connection-variables dialog (local IP and user profile paths)
and the full-desktop captures of the IM001 error.

See also `docs/manuals/` user-manual clients table (updated in df650dcd9) for the DSN recipe.
