# @dottalk.file v1
# subsystem: bindings
# layer: test
# owns: repeated-key and leading-point check through Access and Excel
# project: project.x64base.odbc
# lane: AIF-177
# owner: member.derald
# status: experimental
# entry: pwsh -File tools/odbc_inspect/Test-KeyClients.ps1 -Dll <driver file> -Flavor nolmdb
# invoked_by: manual
# Checks one driver file, installed or not, through .NET, Access (DAO) and Excel:
# a write that repeats a key is refused 23000 and stores nothing, a free key
# lands, and a number may start with its decimal point. The driver is reached by
# a temporary user DSN that points at the file, so nothing is installed and no
# administrator rights are needed. The test table (KPU: primary key LINE_ID,
# unique key PO_ID + LINE_NO, made by DDL CREATE DBF), the DSN and the .accdb are
# removed at the end. Run in 64-bit PowerShell 7, from a normal terminal: Excel does
# not see a DSN written by a shell inside the Claude app ("General ODBC Error"). A missing client is a SKIP.
param([Parameter(Mandatory)][string]$Dll,
      [ValidateSet('nolmdb', 'lmdb')][string]$Flavor = 'nolmdb')
$ErrorActionPreference = 'Stop'
if (-not [Environment]::Is64BitProcess) { throw 'needs 64-bit PowerShell 7' }
$Dll = (Resolve-Path -LiteralPath $Dll).Path
$files = [ordered]@{
  'dbf/KPU.dbf' = 'ZH4MGAMAAAAzAREAAAAAAAAAAAAAAAAAAAAAAAADAAADAAAAAAAAADMBAAAAAAAAEQAAAAAAAAABAAAAAAAAAAoAAAAAAAAAAQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAATElORV9JRAAAAABOAQAAAAYAAAAAAAAAAAAAAAAAAABQT19JRAAAAAAAAE4HAAAABgAAAAAAAAAAAAAAAAAAAExJTkVfTk8AAAAATg0AAAAEAAAAAAAAAAAAAAAAAAAADVg2NE0CAAAAcgAAAAAAAAADAAAALAAAAAMAAABcAAAAFgAAAAAAAAAAAAAAAQAAAAMAAAAHAAEABgAAAAIAAAAKAAAABQAAAAYAAAADAAAADwAAAAcAAAAEAAAAS1BVTElORV9JRFBPX0lETElORV9OTyAgICAgIDEgICAxMDAgICAxICAgICAgMiAgIDEwMCAgIDIgICAgICAzICAgMTAxICAgMRo='
  'schemas/SYSKEY.dbf' = 'ZH4MGAEAAACDArcBAAAAAAAAAAAAAAAAAAAAAAADAAABAAAAAAAAAIMCAAAAAAAAtwEAAAAAAAABAAAAAAAAAAgAAAAAAAAAAQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAS0VZX0lEAAAAAABOAQAAAAoAAAAAAAAAAAAAAAAAAABUQUJMRV9OQU1FAEMLAAAAQAAAAAAAAAAAAAAAAAAAAEtFWV9OQU1FAAAAQ0sAAAAgAAAAAAAAAAAAAAAAAAAAS0VZX0tJTkQAAABDawAAAAgAAAAAAAAAAAAAAAAAAABOVUxMUwAAAAAAAENzAAAAAQAAAAAAAAAAAAAAAAAAAE9SSUdJTgAAAAAAQ3QAAAD+AAAAAAAAAAAAAAAAAAAAQUNUSVZFAAAAAABDcgEAAAEAAAAAAAAAAAAAAAAAAABWRVJfQVQAAAAAAENzAQAAFAAAAAAAAAAAAAAAAAAAAEJZX01FTUJFUgAAQ4cBAAAwAAAAAAAAAAAAAAAAAAAADVg2NE0CAAAAAgEAAAAAAAAGAAAALAAAAAkAAAC8AAAARgAAAAAAAAAAAAAAAQAAAAYAAAAGAAAACgAAAAIAAAAMAAAACgAAAEAAAAADAAAAFgAAAAgAAAAgAAAABAAAAB4AAAAIAAAACAAAAAUAAAAmAAAABQAAAAEAAAAGAAAAKwAAAAYAAAD+AAAABwAAADEAAAAGAAAAAQAAAAgAAAA3AAAABgAAABQAAAAJAAAAPQAAAAkAAAAwAAAAU1lTS0VZS0VZX0lEVEFCTEVfTkFNRUtFWV9OQU1FS0VZX0tJTkROVUxMU09SSUdJTkFDVElWRVZFUl9BVEJZX01FTUJFUiAgICAgICAgICAxS1BVICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgIFVRX1BPX0xJTkUgICAgICAgICAgICAgICAgICAgICAgVU5JUVVFICBERERMIEtQVS5zY2hlbWEuanNvbiAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICBUMjAyNi0xMi0yNFQwMTo1MDo1OVptZW1iZXIjNC9raW5kMCAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAa'
  'schemas/SYSKEYFLD.dbf' = 'ZH4MGAIAAABVAtIAAAAAAAAAAAAAAAAAAAAAAAADAAACAAAAAAAAAFUCAAAAAAAA0gAAAAAAAAABAAAAAAAAAAgAAAAAAAAAAQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAS0ZMRF9JRAAAAABOAQAAAAoAAAAAAAAAAAAAAAAAAABUQUJMRV9OQU1FAEMLAAAAQAAAAAAAAAAAAAAAAAAAAEtFWV9OQU1FAAAAQ0sAAAAgAAAAAAAAAAAAAAAAAAAAS0VZX1NFUQAAAABOawAAAAIAAAAAAAAAAAAAAAAAAABGSUVMRF9OQU1FAENtAAAAIAAAAAAAAAAAAAAAAAAAAEFDVElWRQAAAAAAQ40AAAABAAAAAAAAAAAAAAAAAAAAVkVSX0FUAAAAAABDjgAAABQAAAAAAAAAAAAAAAAAAABCWV9NRU1CRVIAAEOiAAAAMAAAAAAAAAAAAAAAAAAAAA1YNjRNAgAAAPQAAAAAAAAACQAAACwAAAAIAAAArAAAAEgAAAAAAAAAAAAAAAEAAAAJAAAABwAAAAoAAAACAAAAEAAAAAoAAABAAAAAAwAAABoAAAAIAAAAIAAAAAQAAAAiAAAABwAAAAIAAAAFAAAAKQAAAAoAAAAgAAAABgAAADMAAAAGAAAAAQAAAAcAAAA5AAAABgAAABQAAAAIAAAAPwAAAAkAAAAwAAAAU1lTS0VZRkxES0ZMRF9JRFRBQkxFX05BTUVLRVlfTkFNRUtFWV9TRVFGSUVMRF9OQU1FQUNUSVZFVkVSX0FUQllfTUVNQkVSICAgICAgICAgIDFLUFUgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgVVFfUE9fTElORSAgICAgICAgICAgICAgICAgICAgICAgMVBPX0lEICAgICAgICAgICAgICAgICAgICAgICAgICAgVDIwMjYtMTItMjRUMDE6NTA6NTlabWVtYmVyIzQva2luZDAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgIDJLUFUgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgVVFfUE9fTElORSAgICAgICAgICAgICAgICAgICAgICAgMkxJTkVfTk8gICAgICAgICAgICAgICAgICAgICAgICAgVDIwMjYtMTItMjRUMDE6NTA6NTlabWVtYmVyIzQva2luZDAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgGg=='
}
$script:bad = 0
$script:skip = 0
function Test-Equal([string]$Name, $Got, $Expected) {
  $ok = "$Got" -ceq "$Expected"
  if (-not $ok) { $script:bad++ }
  Write-Host ("  {0} {1}: {2}{3}" -f $(if ($ok) { 'PASS' } else { 'FAIL' }), $Name, $Got, $(if ($ok) { '' } else { " (expected $Expected)" }))
}
function Write-Skip([string]$Name, [string]$Why) { $script:skip++; Write-Host "  SKIP ${Name}: $Why" }
function Get-Scalar([string]$Sql) {
  $conn = [System.Data.Odbc.OdbcConnection]::new($cs)
  try { $conn.Open(); $c = $conn.CreateCommand(); $c.CommandText = $Sql; return $c.ExecuteScalar() } finally { $conn.Dispose() }
}
# SQLSTATE of a statement, or '00000'.
function Get-State([string]$Sql) {
  $conn = [System.Data.Odbc.OdbcConnection]::new($cs)
  try {
    $conn.Open(); $c = $conn.CreateCommand(); $c.CommandText = $Sql
    try { [void]$c.ExecuteNonQuery(); return '00000' }
    catch {
      $e = $_.Exception; while ($e -and $e -isnot [System.Data.Odbc.OdbcException]) { $e = $e.InnerException }
      if (-not $e) { throw }
      return $e.Errors[0].SQLState
    }
  } finally { $conn.Dispose() }
}

$dsn = "x64base_keytest_$PID"
$dsnKey = "HKCU:\SOFTWARE\ODBC\ODBC.INI\$dsn"
$dsnList = 'HKCU:\SOFTWARE\ODBC\ODBC.INI\ODBC Data Sources'
$tmp = Join-Path ([IO.Path]::GetTempPath()) $dsn
if (Test-Path $tmp) { throw "$tmp already exists" }
try {
  foreach ($n in $files.Keys) {
    $p = Join-Path $tmp $n
    [void](New-Item -ItemType Directory -Force (Split-Path $p))
    [IO.File]::WriteAllBytes($p, [Convert]::FromBase64String($files[$n]))
  }
  $data = Join-Path $tmp 'dbf'
  if ($IsWindows) {
    if (Test-Path $dsnKey) { throw "$dsnKey already exists" }
    [void](New-Item -Path $dsnKey -Force)
    Set-ItemProperty $dsnKey -Name Driver -Value $Dll
    Set-ItemProperty $dsnKey -Name DATABASE -Value $data
    Set-ItemProperty $dsnKey -Name ACCESS -Value 'READWRITE'
    if (-not (Test-Path $dsnList)) { [void](New-Item -Path $dsnList -Force) }
    Set-ItemProperty $dsnList -Name $dsn -Value 'x64base ODBC (key test)'
    $cs = "DSN=$dsn"
  } else { $cs = "DRIVER={$Dll};DATABASE=$data;ACCESS=READWRITE" }

  Write-Host '.NET'
  $conn = [System.Data.Odbc.OdbcConnection]::new($cs)
  try { $conn.Open(); Write-Host "  driver $($conn.ServerVersion)"; Test-Equal 'flavor' ($conn.ServerVersion -split ' ')[-1] $Flavor } finally { $conn.Dispose() }
  Test-Equal 'INSERT of a held key' (Get-State 'INSERT INTO KPU (PO_ID, LINE_NO) VALUES (100, 2)') '23000'
  Test-Equal 'UPDATE onto a held key' (Get-State 'UPDATE KPU SET LINE_NO = 1 WHERE LINE_ID = 2') '23000'
  Test-Equal 'INSERT of a free key' (Get-State 'INSERT INTO KPU (PO_ID, LINE_NO) VALUES (100, 3)') '00000'
  Test-Equal 'rows' (Get-Scalar 'SELECT COUNT(*) FROM KPU') 4
  Test-Equal 'WHERE PO_ID * .5 = 50' (Get-Scalar 'SELECT COUNT(*) FROM KPU WHERE PO_ID * .5 = 50') 3

  Write-Host 'Access (DAO)'
  $dao = $null
  if ($IsWindows) { try { $dao = New-Object -ComObject DAO.DBEngine.120 } catch { $dao = $null } }
  if (-not $dao) { Write-Skip 'Access' 'DAO.DBEngine.120 is not available in this process' }
  else {
    $db = $null; $td = $null; $rs = $null; $q = $null
    # A write through the linked table: '00000', or the SQLSTATE named in the ODBC error.
    $write = {
      param([scriptblock]$Do)
      try { & $Do; return '00000' }
      catch {
        $all = @(for ($i = 0; $i -lt $dao.Errors.Count; $i++) { $dao.Errors.Item($i).Description }) -join ' | '
        if ($all -match '\b23000\b') { return '23000' }
        return "error: $all"
      }
    }
    try {
      $db = $dao.CreateDatabase((Join-Path $tmp 'keytest.accdb'), ';LANGID=0x0409;CP=1252;COUNTRY=0')
      $td = $db.CreateTableDef('KPU'); $td.Connect = "ODBC;DSN=$dsn"; $td.SourceTableName = 'KPU'
      $db.TableDefs.Append($td)
      $rs = $db.OpenRecordset('KPU', 2)   # dynaset
      Test-Equal 'linked table can be edited' $rs.Updatable 'True'
      Test-Equal 'add a held key' (& $write { $rs.AddNew(); $rs.Fields.Item('PO_ID').Value = 100; $rs.Fields.Item('LINE_NO').Value = 1; $rs.Update() }) '23000'
      if ($rs.EditMode) { $rs.CancelUpdate() }
      Test-Equal 'add a free key' (& $write { $rs.AddNew(); $rs.Fields.Item('PO_ID').Value = 100; $rs.Fields.Item('LINE_NO').Value = 4; $rs.Update() }) '00000'
      $rs.FindFirst('LINE_ID = 2')
      Test-Equal 'edit onto a held key' (& $write { $rs.Edit(); $rs.Fields.Item('LINE_NO').Value = 1; $rs.Update() }) '23000'
      if ($rs.EditMode) { $rs.CancelUpdate() }
      $q = $db.OpenRecordset('SELECT COUNT(*) AS N FROM KPU WHERE PO_ID * .5 = 50')
      Test-Equal 'WHERE PO_ID * .5 = 50' $q.Fields.Item(0).Value 4
      $q.Close()
    } finally {
      if ($rs) { $rs.Close() }
      if ($db) { $db.Close() }
      # Access keeps the ODBC connection, and so the table file, open until every DAO object is let go.
      foreach ($o in $q, $rs, $td, $db, $dao) { if ($o) { [void][Runtime.InteropServices.Marshal]::FinalReleaseComObject($o) } }
      $q = $rs = $td = $db = $dao = $null
    }
    Test-Equal 'rows after Access' (Get-Scalar 'SELECT COUNT(*) FROM KPU') 5
  }

  Write-Host 'Excel'
  $xl = $null
  if ($IsWindows) { try { $xl = New-Object -ComObject Excel.Application } catch { $xl = $null } }
  if (-not $xl) { Write-Skip 'Excel' 'Excel.Application is not available' }
  else {
    try {
      $xl.Visible = $false; $xl.DisplayAlerts = $false
      $wb = $xl.Workbooks.Add(); $ws = $wb.Worksheets.Item(1)
      $qt = $ws.QueryTables.Add("ODBC;DSN=$dsn", $ws.Range('A1'), 'SELECT LINE_ID, PO_ID, LINE_NO FROM KPU WHERE PO_ID * .5 = 50.5')
      $qt.BackgroundQuery = $false
      [void]$qt.Refresh($false)
      Test-Equal 'heading' $ws.Range('B1').Text 'PO_ID'
      Test-Equal 'row read' ('{0},{1},{2}' -f $ws.Range('A2').Text, $ws.Range('B2').Text, $ws.Range('C2').Text) '3,101,1'
      $wb.Close($false)
    } finally { $xl.Quit(); [void][Runtime.InteropServices.Marshal]::ReleaseComObject($xl) }
  }
} finally {
  [System.Data.Odbc.OdbcConnection]::ReleaseObjectPool()
  [GC]::Collect(); [GC]::WaitForPendingFinalizers()
  if ($IsWindows) {
    if (Test-Path $dsnKey) { Remove-Item $dsnKey -Recurse }
    if (Test-Path $dsnList) { Remove-ItemProperty $dsnList -Name $dsn -ErrorAction SilentlyContinue }
  }
  if (Test-Path $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue }
  if (Test-Path $tmp) { Write-Host "note: could not remove $tmp" }
}
Write-Host "VERDICT $(if ($script:bad) { "FAIL ($($script:bad))" } else { 'PASS' })$(if ($script:skip) { ", $($script:skip) client(s) skipped" })"
exit $(if ($script:bad) { 1 } else { 0 })
