# @dottalk.file v1
# subsystem: bindings
# layer: test
# owns: installed-driver Excel Power Query check
# project: project.x64base.odbc
# lane: AIF-177
# owner: member.derald
# status: experimental
# entry: pwsh -File tools/odbc_inspect/Test-ExcelPowerQuery.ps1
# invoked_by: manual
# Excel / Power Query check of the installed x64base ODBC driver (ODBC-014, 2026-12-03).
# Drives a hidden Excel through COM: adds a Power Query query, refreshes it into a
# table and saves the workbook. Uses the driver REGISTERED for Excel (the DLL under
# C:\ProgramData\x64base\odbc), not the harness build. Set X64BASE_ODBC_TRACE to a
# file path first to log every driver call and the SQL text Power Query sends.
# Default: the SQL-statement path. Pass -Formula for any other M query, e.g. a
# navigator filter: Odbc.DataSource(...){[Name="customers"]}[Data] then Table.SelectRows.
# Run in 64-bit PowerShell 7.
param([string]$Out = 'D:\code\ccode\build-odbc-inspect\excel-demo\x64base_odbc_demo.xlsx',
      [string]$Formula = '')
$ErrorActionPreference = 'Stop'
$cs = 'DRIVER={x64base ODBC (experimental)};DATABASE=C:\ProgramData\x64base\odbc\sample;'
if (-not $Formula) {
  $Formula = 'let Source = Odbc.Query("' + $cs + '", "SELECT CUST_ID, NAME, STATE, CREDIT FROM customers ORDER BY NAME") in Source'
}
New-Item -ItemType Directory -Force (Split-Path $Out) | Out-Null
$xl = New-Object -ComObject Excel.Application
$xl.Visible = $false; $xl.DisplayAlerts = $false
try {
  "Excel $($xl.Version), 64-bit process: $([Environment]::Is64BitProcess)"
  $wb = $xl.Workbooks.Add()
  $q = $wb.Queries.Add('Customers', $Formula)
  $ws = $wb.Worksheets.Item(1); $ws.Name = 'Customers'
  $conn = "OLEDB;Provider=Microsoft.Mashup.OleDb.1;Data Source=`$Workbook`$;Location=Customers;Extended Properties=`"`""
  $lo = $ws.ListObjects.Add(0, $conn, $true, 1, $ws.Range('A1'))
  $lo.QueryTable.CommandType = 2
  $lo.QueryTable.CommandText = 'SELECT * FROM [Customers]'
  $lo.QueryTable.BackgroundQuery = $false
  try { $null = $lo.QueryTable.Refresh($false); 'REFRESH OK' } catch { "REFRESH FAILED: $($_.Exception.Message)" }
  $used = $ws.UsedRange
  "rows=$($used.Rows.Count) cols=$($used.Columns.Count)"
  for ($r = 1; $r -le [Math]::Min($used.Rows.Count, 8); $r++) {
    ($(for ($c = 1; $c -le $used.Columns.Count; $c++) { $ws.Cells.Item($r, $c).Text }) -join ' | ')
  }
  $wb.SaveAs($Out, 51); "saved $Out"
  $wb.Close($false)
} finally {
  $xl.Quit(); [void][Runtime.InteropServices.Marshal]::ReleaseComObject($xl)
}
