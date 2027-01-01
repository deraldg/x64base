# Cascade ERP in Power BI Desktop

Status: review needed. First run 2026-12-30 on Grimwood (Windows), Power BI
Desktop 2.161 (Store, 64-bit), x64base ODBC driver 0.3.16, lmdb flavor.

A Power BI Project over the Cascade Precision Mfg sample. Power BI reads the
tables through the x64base ODBC driver. Nothing here writes to Cascade: the
DSN is read only.

## Open it

1. Install the x64base ODBC driver and have the DSN `x64base_cascade_lmdb`
   (`docs/manuals/user/odbc.md`, section 3).
2. Double-click `Cascade.pbip`.
3. Press **Refresh now** on the yellow bar. The project holds no data until
   the first refresh. If Power BI asks for credentials, choose "Default or
   Custom" and leave it blank.

To read another DSN, change the `DSN` parameter (Transform data, Edit
parameters).

## Pages

Each page rebuilds reports the Cascade sample app already has
(`docs/manuals/developer/dev/dev-48-cascade-sample-app.md`, section 4a).

| Page | Cascade reports |
| --- | --- |
| Overview | headline totals |
| Sales | Open sales orders, AR aging |
| Purchasing | AP aging, Three-way match |
| Inventory | Available stock, Reorder alert |
| Production | Work order status, BOM explosion |
| Finance | Trial balance |
| Checks | every total here beside Cascade's saved `CASCADE_v_*` copy |

The reports are worked out from the base tables. "Days past due" counts to
the day of the refresh; the saved aging copies hold the day they were built.

## Expected values (sample folder as installed)

| Value | Expected |
| --- | --- |
| Open sales orders | 5 orders, 6,949.75 |
| Customers owe (AR aging balance) | 4 invoices, 5,151.50 |
| We owe vendors (AP aging balance) | 3 invoices, 6,142.50 |
| Available stock | 27 lines, 955 |
| Reorder alert | 14 lines |
| Three-way match | 6 orders, 5 not matching, received 6,733.40 |
| Trial balance | debits 14,794.75 = credits 14,794.75 |
| Work orders | 6 orders, 22 ordered, 11 completed |

Measured 2026-12-30: after the refresh, the Checks table said "Same" on all
ten rows, read from the loaded model with a DAX query. All seven pages
were seen on screen by Derald Grimwood the same day, and the numbers on them
are the expected values above.

## How the files are made

`tools/cascade_erp/generate_power_bi.py` writes everything in this folder
except this file. Column headings and number kinds come from the captions in
`dottalkpp/data/systems/cascade_erp/display/`. IDs become whole numbers,
amounts fixed decimals, and the text dates real dates, inside Power BI only.

The files here are as Power BI Desktop saved them on 2026-12-30, after the
generator wrote them. The save changed no report or table design. It put the
lines of each file in its own order, moved the format versions up, and added
a phone layout for every page (the `mobile.json` files).

Running the generator again writes its own form back and drops the phone
layout. So either change the generator and run it again, or change the
report in Power BI and save.

Power BI Desktop is a Microsoft product. It is used here, not shipped.
