# @dottalk.file v1
# subsystem: bindings
# layer: generator
# owns: Cascade ERP Excel workbook with live Power Query views
# project: project.x64base.odbc
# lane: AIF-177
# owner: member.derald
# status: experimental
# entry: pwsh -File tools/odbc_inspect/New-CascadeErpWorkbook.ps1
# invoked_by: manual
# Cascade Precision ERP views in Excel, live through the x64base ODBC driver (ODBC-015, 2026-12-03).
# Builds one workbook: one Power Query query and one sheet per view, each running
# the view's SQLSEL translation (the same text the Cascade oracle regression checks
# against SQLite: dottalkpp/data/scripts/sqlsel_cascade_oracle_regression.dts).
# Uses the driver REGISTERED for Excel. The Cascade DBFs must be in the data root
# below (copied there from dottalkpp\data\systems\cascade_erp\dbf; Power Query keys
# saved credentials to the exact connection string, so the existing root is reused).
# Run in 64-bit PowerShell 7. Open the saved workbook and press Refresh All.
param([string]$Out = 'D:\code\ccode\build-odbc-inspect\excel-demo\cascade_erp_views.xlsx',
      [string]$Root = 'C:\ProgramData\x64base\odbc\sample')
$ErrorActionPreference = 'Stop'
$cs = 'DRIVER={x64base ODBC (experimental)};DATABASE=' + $Root + ';'
$views = @(
  @{ Name='Available Stock'; Sql='SELECT I.SKU,W.WAREHOUSE_CODE,S.BIN_LOCATION,S.QTY_ONHAND,S.QTY_COMMITTED,S.QTY_ONHAND - S.QTY_COMMITTED AS AVAILABLE FROM CASCADE_STOCK_LEVELS S JOIN CASCADE_ITEMS I ON I.ITEM_ID = S.ITEM_ID JOIN CASCADE_WAREHOUSES W ON W.WAREHOUSE_ID = S.WAREHOUSE_ID ORDER BY I.SKU,W.WAREHOUSE_CODE' }
  @{ Name='Reorder Alert'; Sql='SELECT I.SKU,W.WAREHOUSE_CODE,S.QTY_ONHAND - S.QTY_COMMITTED AS AVAILABLE,I.REORDER_POINT FROM CASCADE_STOCK_LEVELS S JOIN CASCADE_ITEMS I ON I.ITEM_ID = S.ITEM_ID JOIN CASCADE_WAREHOUSES W ON W.WAREHOUSE_ID = S.WAREHOUSE_ID WHERE S.QTY_ONHAND - S.QTY_COMMITTED <= I.REORDER_POINT ORDER BY I.SKU,W.WAREHOUSE_CODE' }
  @{ Name='BOM Explosion'; Sql='SELECT P.SKU AS PARENT_SKU,H.REVISION,D.SEQUENCE,C.SKU AS COMPONENT_SKU,D.QTY_PER,D.UOM FROM CASCADE_BOM_HEADERS H JOIN CASCADE_ITEMS P ON P.ITEM_ID = H.ITEM_ID JOIN CASCADE_BOM_DETAILS D ON D.BOM_ID = H.BOM_ID JOIN CASCADE_ITEMS C ON C.ITEM_ID = D.COMPONENT_ITEM_ID ORDER BY PARENT_SKU,COMPONENT_SKU' }
  @{ Name='Work Order Status'; Sql='SELECT W.WO_NUMBER,I.SKU,W.STATUS,W.START_DATE,W.DUE_DATE,S.SO_NUMBER FROM CASCADE_WORK_ORDERS W JOIN CASCADE_ITEMS I ON I.ITEM_ID = W.ITEM_ID LEFT JOIN CASCADE_SALES_ORDERS S ON S.SO_ID = W.SO_ID ORDER BY W.WO_NUMBER' }
  @{ Name='Open Sales Orders'; Sql='SELECT O.SO_NUMBER,O.ORDER_DATE,O.REQUIRED_DATE,O.STATUS,C.CUSTOMER_CODE,E.FIRST_NAME,E.LAST_NAME,O.TOTAL_AMOUNT FROM CASCADE_SALES_ORDERS O JOIN CASCADE_CUSTOMERS C ON C.CUSTOMER_ID = O.CUSTOMER_ID LEFT JOIN CASCADE_EMPLOYEES E ON E.EMPLOYEE_ID = O.SALES_REP_ID WHERE ALLTRIM(O.STATUS) <> ''CLOSED'' AND ALLTRIM(O.STATUS) <> ''CANCELLED'' ORDER BY O.SO_NUMBER' }
  @{ Name='Trial Balance'; Sql='SELECT A.ACCOUNT_CODE,A.ACCOUNT_NAME,A.ACCOUNT_TYPE,A.NORMAL_BALANCE,COALESCE(SUM(J.DEBIT),0.0) AS TOTAL_DEBIT,COALESCE(SUM(J.CREDIT),0.0) AS TOTAL_CREDIT,COALESCE(SUM(J.DEBIT),0.0) - COALESCE(SUM(J.CREDIT),0.0) AS NET FROM CASCADE_GL_ACCOUNTS A LEFT JOIN CASCADE_GL_JOURNAL J ON J.ACCOUNT_ID = A.ACCOUNT_ID GROUP BY A.ACCOUNT_ID,A.ACCOUNT_CODE,A.ACCOUNT_NAME,A.ACCOUNT_TYPE,A.NORMAL_BALANCE ORDER BY A.ACCOUNT_CODE' }
  @{ Name='Three Way Match'; Sql='SELECT P.PO_ID,P.PO_NUMBER,V.VENDOR_CODE,V.VENDOR_NAME,ROUND(COALESCE(P.TOTAL_AMOUNT,0),2) AS PO_TOTAL,ROUND(COALESCE(SUM(R.QTY_ACCEPTED * PL.UNIT_PRICE),0),2) AS RECEIVED_VALUE,ROUND(COALESCE(AP.TOTAL_AMOUNT,0),2) AS INVOICE_TOTAL,CASE WHEN ROUND(COALESCE(P.TOTAL_AMOUNT,0),2) = ROUND(COALESCE(SUM(R.QTY_ACCEPTED * PL.UNIT_PRICE),0),2) AND ROUND(COALESCE(P.TOTAL_AMOUNT,0),2) = ROUND(COALESCE(AP.TOTAL_AMOUNT,0),2) THEN ''MATCHED'' ELSE ''MISMATCH'' END AS MATCH_STATUS FROM CASCADE_PURCHASE_ORDERS P JOIN CASCADE_VENDORS V ON V.VENDOR_ID = P.VENDOR_ID LEFT JOIN CASCADE_PO_LINES PL ON PL.PO_ID = P.PO_ID LEFT JOIN CASCADE_RECEIVING R ON R.POLINE_ID = PL.POLINE_ID LEFT JOIN CASCADE_AP_INVOICES AP ON AP.PO_ID = P.PO_ID GROUP BY P.PO_ID,P.PO_NUMBER,V.VENDOR_CODE,V.VENDOR_NAME,AP.AP_INVOICE_ID,AP.TOTAL_AMOUNT,P.TOTAL_AMOUNT ORDER BY P.PO_NUMBER' }
  @{ Name='AR Aging'; Sql='SELECT R.AR_INVOICE_ID,R.INVOICE_NUMBER,C.CUSTOMER_CODE,C.CUSTOMER_NAME,R.INVOICE_DATE,R.DUE_DATE,CTOD(''2026-04-30'') - CTOD(R.DUE_DATE) AS DAYS_PAST_DUE,R.TOTAL_AMOUNT,R.AMOUNT_PAID,R.TOTAL_AMOUNT - R.AMOUNT_PAID AS BALANCE,R.STATUS FROM CASCADE_AR_INVOICES R JOIN CASCADE_CUSTOMERS C ON C.CUSTOMER_ID = R.CUSTOMER_ID WHERE ALLTRIM(R.STATUS) = ''OPEN'' OR ALLTRIM(R.STATUS) = ''PARTIAL'' ORDER BY R.INVOICE_NUMBER' }
  @{ Name='AP Aging'; Sql='SELECT A.AP_INVOICE_ID,A.INVOICE_NUMBER,V.VENDOR_CODE,V.VENDOR_NAME,A.INVOICE_DATE,A.DUE_DATE,CTOD(''2026-04-30'') - CTOD(A.DUE_DATE) AS DAYS_PAST_DUE,A.TOTAL_AMOUNT,A.AMOUNT_PAID,A.TOTAL_AMOUNT - A.AMOUNT_PAID AS BALANCE,A.STATUS FROM CASCADE_AP_INVOICES A LEFT JOIN CASCADE_VENDORS V ON V.VENDOR_ID = A.VENDOR_ID WHERE ALLTRIM(A.STATUS) = ''OPEN'' OR ALLTRIM(A.STATUS) = ''PARTIAL'' ORDER BY A.INVOICE_NUMBER' }
)
New-Item -ItemType Directory -Force (Split-Path $Out) | Out-Null
$xl = New-Object -ComObject Excel.Application
$xl.Visible = $false; $xl.DisplayAlerts = $false
$failed = 0
try {
  $wb = $xl.Workbooks.Add()
  while ($wb.Worksheets.Count -lt $views.Count) { $null = $wb.Worksheets.Add([Type]::Missing, $wb.Worksheets.Item($wb.Worksheets.Count)) }
  for ($i = 0; $i -lt $views.Count; $i++) {
    $v = $views[$i]; $qname = $v.Name -replace ' ', '_'
    $formula = 'let Source = Odbc.Query("' + $cs + '", "' + $v.Sql + '") in Source'
    $null = $wb.Queries.Add($qname, $formula)
    $ws = $wb.Worksheets.Item($i + 1); $ws.Name = $v.Name
    $conn = "OLEDB;Provider=Microsoft.Mashup.OleDb.1;Data Source=`$Workbook`$;Location=$qname;Extended Properties=`"`""
    $lo = $ws.ListObjects.Add(0, $conn, $true, 1, $ws.Range('A1'))
    $lo.QueryTable.CommandType = 2
    $lo.QueryTable.CommandText = "SELECT * FROM [$qname]"
    $lo.QueryTable.BackgroundQuery = $false
    try { $null = $lo.QueryTable.Refresh($false); "{0,-18} rows={1}" -f $v.Name, ($lo.ListRows.Count) }
    catch { $failed++; "{0,-18} FAILED: {1}" -f $v.Name, $_.Exception.Message }
  }
  $wb.Worksheets.Item(1).Activate()
  $wb.SaveAs($Out, 51); "saved $Out"
  $wb.Close($false)
} finally {
  $xl.Quit(); [void][Runtime.InteropServices.Marshal]::ReleaseComObject($xl)
}
exit $failed
