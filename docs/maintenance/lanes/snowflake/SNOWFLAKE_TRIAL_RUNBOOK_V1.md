# Snowflake trial runbook (AIF-211, DQ-0227) -- V1

Sleet is the x64base-to-Snowflake interface. As of 2026-12-21 PT. Audience: the owner, at Grimwood. Lane plan and rulings:
`SNOWFLAKE_INTEGRATION_PLAN_V1.md` in this folder.

The trial clock starts at sign-up, so everything that can be done without an account is part 1.
Do part 1 to the end first. Sign up only when its summary has no FAIL.

| State on 2026-12-21 PT | |
| --- | --- |
| Tested in the cloud (Linux build, SQLite stand-in) | the import, export, totals and grading statements |
| Not tested until part 1 runs on Grimwood | the Snowflake driver loading, the Windows SQLite driver, the full Windows check |
| Not tested until an account exists | the account SQL, the DSN, the token, Snowflake's own type reporting |

## How long a trial lasts

- The normal trial: 30 days, or until the free credit is used up, whichever comes first. Then the
  account is suspended until a payment card is added. Do not add a card for this test.
- The student trial: Snowflake has a student sign-up page,
  <https://signup.snowflake.com/?trial=student>. Other sites say it runs 120 days. No Snowflake
  page read for this runbook confirms the 120 days, or says whether a school address is needed.
  Read the terms on that page before you press the button; if they show the longer period, take it.
- The test itself needs about one hour of your time, so 30 days is enough.

## Part 1: rehearsal, before sign-up

1. Run the readiness check. The merge-check runner also runs it by itself after the merge.

   ```powershell
   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-SNOWFLAKEKIT-Windows.ps1
   ```

2. Open dottalkpp with the two switches on. They last only for this window.

   ```powershell
   cd D:\code\ccode
   $env:DOTTALK_ALLOW_HOST_COMMANDS = '1'
   $env:DOTTALK_ALLOW_NETWORK = '1'
   .\datarun.ps1
   ```

3. Type these lines in dottalkpp, one at a time. The first asks for your password.

   ```text
   USER LOGIN member.derald
   DOTSCRIPT D:\code\ccode\tmp\snowflake_kit\rehearse.dts OUT D:\code\ccode\tmp\snowflake_kit\rehearse_out.txt
   QUIT
   ```

4. Grade it.

   ```powershell
   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-SNOWFLAKEKIT-Windows.ps1 -GradeOnly
   ```

The rehearsal reads a SQLite file filled from the house SF 0.01 data, through the same ODBC
commands the live run uses. It contacts nobody.

## Part 2: after the trial starts

1. Sign up in your own name. Any edition and region will do; Standard is the cheapest per credit.

2. In Snowflake's web page (Snowsight), open a SQL worksheet and paste
   `tools/odbc/snowflake/snowflake_account_setup.sql`. Run statements 1 to 8 one at a time. Put your
   own address into statement 6. Keep the result of statement 8. Do not run statement 9 yet.

3. Make the DSN. Replace `MYORG-MYACCOUNT` with the result of statement 8.

   ```powershell
   $account = 'MYORG-MYACCOUNT'
   pwsh -NoProfile -File D:\code\ccode\tools\odbc\snowflake\New-SnowflakeDsn.ps1 -Account $account
   ```

4. Write a fresh live script. One made before 2026-12-22 deletes same-named indexes from the shared
   `data\lmdb` and `data\indexes` folders (it took `customer` in the rehearsal); a fresh one keeps to
   its own run folder.

   ```powershell
   cd D:\code\ccode
   .\.venv312\Scripts\python.exe .\tools\odbc\snowflake\snowflake_kit.py make --mode live
   Select-String -Path .\tmp\snowflake_kit\live.dts -Pattern 'SET PATH (INDEXES|LMDB)'
   ```

   The last line must print two lines, both inside `tmp\snowflake_kit\live_...`. If not, stop.
   Then open dottalkpp the same way as in part 1, step 2, and type:

   ```text
   USER LOGIN member.derald
   ODBC CRED SET snowflake USER X64BASE_SVC
   ```

   It now waits at a hidden password prompt.

5. Run statement 9 in Snowsight. Copy the `token_secret` value, paste it at the hidden prompt and
   press Enter. Nothing shows while you paste. The token is shown once; if it is lost, remove it
   (last line of the SQL file) and run statement 9 again. Never put it in a chat, a file or a
   script. Windows Credential Manager keeps it.

6. In the same dottalkpp window, run the live script:

   ```text
   DOTSCRIPT D:\code\ccode\tmp\snowflake_kit\live.dts OUT D:\code\ccode\tmp\snowflake_kit\live_out.txt
   QUIT
   ```

7. Grade it with the same command as part 1, step 4. The grader reads the whole house SF 1 data for
   the totals, so give it a few minutes.

## What the live run proves

- Eight tables of `SNOWFLAKE_SAMPLE_DATA.TPCH_SF1` land as x64 tables. Region and nation land whole;
  the others land as a key range. Every value is compared with the house SF 1 data.
- Row counts, key sums and money sums of all eight whole tables, plus TPC-H Q01 and Q06, are
  computed by Snowflake and compared exactly.
- Snowflake's types: what lands, as what, and what is refused (rows named `type ...`).
- A DELETE is refused, and no password is in the files.

The house data comes from DuckDB's TPC-H generator. If only a comment column differs, the likely
reason is a different generator version, not the import; report it before calling it a fault.
These are TPC-H-derived queries, not a TPC benchmark result.

## If it does not connect

| Message says | Likely cause | Do |
| --- | --- | --- |
| host commands are off, or network is off | the two switches are not set in this window | part 1, step 2 |
| no stored credential named snowflake | the token was not stored | part 2, steps 4 and 5 |
| the address is not allowed | your home address changed, or statement 6 has the wrong one | the `ALTER NETWORK RULE` line at the end of the SQL file |
| incorrect username or password | the token expired, or this driver wants the token elsewhere (G3) | stop and report the message; it holds no secret |

Our client gives a connection 15 seconds. If the first try times out, try once more.

## Sample queries

Type them in dottalkpp after `USER LOGIN` and this line:

```text
ODBC CONNECT sf DSN x64base_snowflake UseCurrentCatalog=true CRED snowflake
```

```text
ODBC COLUMNS sf TPCH_SF1.ORDERS
ODBC QUERY sf SELECT COUNT(*) AS n FROM lineitem
ODBC QUERY sf SELECT o_orderpriority, COUNT(*) AS n FROM orders GROUP BY o_orderpriority ORDER BY o_orderpriority
ODBC QUERY sf SELECT n_name, COUNT(*) AS customers FROM customer JOIN nation ON c_nationkey = n_nationkey GROUP BY n_name ORDER BY customers DESC
ODBC IMPORT sf TO D:\code\ccode\tmp\snowflake_kit\big_orders OVERWRITE QUERY SELECT CAST(o_orderkey AS DECIMAL(10,0)) AS o_orderkey, o_orderdate, o_totalprice FROM orders WHERE o_totalprice > 500000
ODBC DISCONNECT ALL
```

## Known gaps

| Gap | What happens | Way round it today |
| --- | --- | --- |
| G1 whole numbers | Snowflake's whole-number columns are NUMBER(38,0). Our client refuses more than 20 digits. | Use a schema file (`SCHEMA <file>`), or `CAST(x AS DECIMAL(10,0))` in the query. The engine fix is DQ-0228. |
| G2 time zones | An x64 T field holds whole seconds in UTC. A TIMESTAMP_TZ may lose its offset; a fraction of a second is refused. | `CAST(CONVERT_TIMEZONE('UTC', x) AS TIMESTAMP_NTZ(0))` |
| G3 token | Our client sends the token as the password. Snowflake documents that for drivers in general; the ODBC page shows a separate TOKEN setting. Unproven until the live run. | None. If refused, a small engine change sends the stored secret as TOKEN. |
| G4 network switch | Snowflake counts as a network driver. | Set both switches, as above. |
| G5 the word REPLACE | The read-only check refuses REPLACE anywhere in a statement, so the SQL function `REPLACE()` is refused too. | `TRANSLATE` or `REGEXP_REPLACE` |

## Cost and safety

- The warehouse is the smallest size, stops after 60 idle seconds, and is capped at 10 credits a month.
- dottalkpp signs in as `X64BASE_SVC`, which can read the sample data and nothing else, only from
  your address. Your own login has no address rule, so a new home address cannot lock you out.
- The token lasts 30 days.
- To undo: cancel the token (last line of the SQL file), type `ODBC CRED CLEAR snowflake` in
  dottalkpp, and run `Remove-OdbcDsn -Name x64base_snowflake -DsnType User -Platform 64-bit`.

## Sources

- Trial accounts: <https://docs.snowflake.com/en/user-guide/admin-trial-account>
- Programmatic access tokens: <https://docs.snowflake.com/en/user-guide/programmatic-access-tokens>
- ODBC parameters: <https://docs.snowflake.com/en/developer-guide/odbc/odbc-parameters>
- Sample data: <https://docs.snowflake.com/en/user-guide/sample-data-tpch>
