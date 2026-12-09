# @dottalk.file v1
# subsystem: bindings
# layer: test
# owns: ODBC capability snapshot of the INSTALLED drivers (SQLGetFunctions + SQLGetInfo)
# project: project.x64base.odbc
# lane: AIF-177
# owner: member.derald
# status: experimental
# invoked_by: manual run; feeds tools/odbc_inspect/odbc_capability_matrix.py

<#
.SYNOPSIS
  Ask each installed x64base ODBC driver (nolmdb, lmdb) what it says it can
  do, through the Windows Driver Manager, and write one JSON snapshot per
  flavor. Read-only: it connects READONLY to a data folder, asks, disconnects.
.DESCRIPTION
  For each flavor:
    - the driver DLL the Driver Manager loads (from ODBCINST.INI), its sha256
      and file version;
    - SQLGetFunctions(SQL_API_ODBC3_ALL_FUNCTIONS): the 4000-bit bitmap, kept
      as the list of function ids answered "supported". This is the client's
      view: the Driver Manager adds the functions it implements itself;
    - SQLGetInfo for a fixed list of ids, raw bytes kept as hex plus a decoded
      value (text, 16-bit or 32-bit, as the ODBC spec types each id);
    - a few catalog row counts (SQLTables, SQLGetTypeInfo) as a liveness check.
  Nothing is written to the data folder. No DSN is created.
.EXAMPLE
  cd D:\code\ccode
  & 'C:\Program Files\PowerShell\7\pwsh.exe' -NoProfile -File .\tools\odbc_inspect\capabilities\Get-OdbcCapabilities.ps1
#>
param(
  [string]$Database = 'C:\ProgramData\x64base\odbc\sample',
  [string]$OutDir = '',
  [string[]]$Flavor = @('nolmdb', 'lmdb')
)
$ErrorActionPreference = 'Stop'
if (-not [Environment]::Is64BitProcess) {
  throw 'Run this in 64-bit PowerShell 7 (C:\Program Files\PowerShell\7\pwsh.exe); the 32-bit pwsh cannot load the x64 driver (IM003).'
}
if (-not $OutDir) { $OutDir = $PSScriptRoot }
$drivers = @{
  'nolmdb' = 'x64base ODBC (experimental)'
  'lmdb'   = 'x64base ODBC lmdb (experimental)'
}

Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
public static class OdbcCaps {
  const string DM = "odbc32.dll";
  [DllImport(DM)] static extern short SQLAllocHandle(short t, IntPtr inH, out IntPtr outH);
  [DllImport(DM)] static extern short SQLFreeHandle(short t, IntPtr h);
  [DllImport(DM)] static extern short SQLSetEnvAttr(IntPtr env, int attr, IntPtr val, int len);
  [DllImport(DM, CharSet = CharSet.Unicode)] static extern short SQLDriverConnectW(IntPtr dbc, IntPtr win, string inStr, short inLen, StringBuilder outStr, short cap, out short outLen, ushort completion);
  [DllImport(DM)] static extern short SQLDisconnect(IntPtr dbc);
  [DllImport(DM)] static extern short SQLGetFunctions(IntPtr dbc, ushort fn, [Out] ushort[] supported);
  [DllImport(DM)] static extern short SQLGetInfoW(IntPtr dbc, ushort info, byte[] buf, short cap, out short len);
  [DllImport(DM, CharSet = CharSet.Unicode)] static extern short SQLTablesW(IntPtr st, string c, short cl, string s, short sl, string t, short tl, string ty, short tyl);
  [DllImport(DM)] static extern short SQLGetTypeInfoW(IntPtr st, short type);
  [DllImport(DM)] static extern short SQLFetch(IntPtr st);
  [DllImport(DM, CharSet = CharSet.Unicode)] static extern short SQLGetDiagRecW(short t, IntPtr h, short rec, StringBuilder state, out int native, StringBuilder msg, short cap, out short len);
  static IntPtr env = IntPtr.Zero, dbc = IntPtr.Zero;
  public static string LastDiag = "";
  static string Diag(short t, IntPtr h) {
    var sb = new StringBuilder();
    for (short rec = 1; rec <= 5; rec++) {
      var st = new StringBuilder(6); var msg = new StringBuilder(1024); int nat; short len;
      short d = SQLGetDiagRecW(t, h, rec, st, out nat, msg, 1024, out len);
      if (d != 0 && d != 1) break;
      sb.Append("[" + st + "] " + msg.ToString().Trim() + " ");
    }
    return sb.ToString().Trim();
  }
  public static short Connect(string cs) {
    SQLAllocHandle(1, IntPtr.Zero, out env);
    SQLSetEnvAttr(env, 200, new IntPtr(3), 0);
    SQLAllocHandle(2, env, out dbc);
    var o = new StringBuilder(2048); short ol;
    short rc = SQLDriverConnectW(dbc, IntPtr.Zero, cs, -3, o, 2048, out ol, 0);
    if (rc != 0 && rc != 1) LastDiag = Diag(2, dbc);
    return rc;
  }
  public static void Disconnect() {
    if (dbc != IntPtr.Zero) { SQLDisconnect(dbc); SQLFreeHandle(2, dbc); dbc = IntPtr.Zero; }
    if (env != IntPtr.Zero) { SQLFreeHandle(1, env); env = IntPtr.Zero; }
  }
  // SQL_API_ODBC3_ALL_FUNCTIONS = 999, bitmap of 250 SQLUSMALLINTs.
  public static int[] Functions(out short rc) {
    var bits = new ushort[250];
    rc = SQLGetFunctions(dbc, 999, bits);
    var list = new List<int>();
    for (int i = 0; i < 250 * 16; i++) if ((bits[i >> 4] & (1 << (i & 15))) != 0) list.Add(i);
    return list.ToArray();
  }
  public static byte[] Info(ushort id, out short rc, out short len) {
    var buf = new byte[2048];
    rc = SQLGetInfoW(dbc, id, buf, (short)buf.Length, out len);
    if (rc != 0 && rc != 1) { LastDiag = Diag(2, dbc); return new byte[0]; }
    // A text answer's len is its byte length; a numeric answer's len is not
    // reliable across drivers, so return the whole first 8 bytes for those.
    int n = Math.Max(0, Math.Min((int)len, buf.Length));
    var r = new byte[Math.Max(n, 8)];
    Array.Copy(buf, r, r.Length);
    return r;
  }
  public static int CountRows(string what) {
    IntPtr st; SQLAllocHandle(3, dbc, out st);
    short rc = what == "tables" ? SQLTablesW(st, null, 0, null, 0, "%", -3, null, 0) : SQLGetTypeInfoW(st, 0);
    int n = -1;
    if (rc == 0 || rc == 1) { n = 0; while (true) { short f = SQLFetch(st); if (f != 0 && f != 1) break; n++; } }
    else LastDiag = Diag(3, st);
    SQLFreeHandle(3, st);
    return n;
  }
}
'@

# SQLGetInfo ids asked, with the type the ODBC 3.8 spec gives each answer.
$infoIds = [ordered]@{
  SQL_DRIVER_NAME = @(6, 'str');               SQL_DRIVER_VER = @(7, 'str')
  SQL_DRIVER_ODBC_VER = @(77, 'str');          SQL_DBMS_NAME = @(17, 'str')
  SQL_DBMS_VER = @(18, 'str');                 SQL_DATA_SOURCE_READ_ONLY = @(25, 'str')
  SQL_ACCESSIBLE_TABLES = @(19, 'str');        SQL_PROCEDURES = @(21, 'str')
  SQL_CURSOR_COMMIT_BEHAVIOR = @(23, 'u16');   SQL_DEFAULT_TXN_ISOLATION = @(26, 'u32')
  SQL_IDENTIFIER_QUOTE_CHAR = @(29, 'str');    SQL_MAX_COLUMN_NAME_LEN = @(30, 'u16')
  SQL_MAX_TABLE_NAME_LEN = @(35, 'u16');       SQL_MULT_RESULT_SETS = @(36, 'str')
  SQL_MULTIPLE_ACTIVE_TXN = @(37, 'str');      SQL_OUTER_JOINS = @(38, 'str')
  SQL_SCROLL_OPTIONS = @(44, 'u32');           SQL_TXN_CAPABLE = @(46, 'u16')
  SQL_CONVERT_FUNCTIONS = @(48, 'u32');        SQL_NUMERIC_FUNCTIONS = @(49, 'u32')
  SQL_STRING_FUNCTIONS = @(50, 'u32');         SQL_TIMEDATE_FUNCTIONS = @(52, 'u32')
  SQL_TXN_ISOLATION_OPTION = @(72, 'u32');     SQL_CORRELATION_NAME = @(74, 'u16')
  SQL_NON_NULLABLE_COLUMNS = @(75, 'u16');     SQL_GETDATA_EXTENSIONS = @(81, 'u32')
  SQL_NULL_COLLATION = @(85, 'u16');           SQL_ALTER_TABLE = @(86, 'u32')
  SQL_GROUP_BY = @(88, 'u16');                 SQL_SUBQUERIES = @(95, 'u32')
  SQL_SQL_CONFORMANCE = @(118, 'u32');         SQL_CREATE_TABLE = @(132, 'u32')
  SQL_DROP_TABLE = @(141, 'u32');              SQL_FORWARD_ONLY_CURSOR_ATTRIBUTES1 = @(146, 'u32')
  SQL_ODBC_INTERFACE_CONFORMANCE = @(152, 'u32'); SQL_PARAM_ARRAY_ROW_COUNTS = @(153, 'u32')
  SQL_SQL92_PREDICATES = @(160, 'u32');        SQL_STATIC_CURSOR_ATTRIBUTES1 = @(167, 'u32')
  SQL_AGGREGATE_FUNCTIONS = @(169, 'u32');     SQL_INSERT_STATEMENT = @(172, 'u32')
  SQL_CURSOR_SENSITIVITY = @(10001, 'u32');    SQL_DESCRIBE_PARAMETER = @(10002, 'str')
  SQL_CATALOG_NAME = @(10003, 'str');          SQL_ASYNC_MODE = @(10021, 'u32')
}

$failed = $false
foreach ($f in $Flavor) {
  $name = $drivers[$f]
  if (-not $name) { throw "Unknown flavor '$f' (nolmdb or lmdb)" }
  $reg = Get-ItemProperty -Path "HKLM:\SOFTWARE\ODBC\ODBCINST.INI\$name" -ErrorAction SilentlyContinue
  $dll = if ($reg) { $reg.Driver } else { '' }
  $snap = [ordered]@{
    schema = 'x64base.odbc.capabilities.v1'
    flavor = $f
    driver_name = $name
    measured_at = (Get-Date).ToString('yyyy-MM-ddTHH:mm:sszzz')
    machine = $env:COMPUTERNAME
    database = $Database
    dll = [ordered]@{ path = $dll; sha256 = ''; file_version = ''; file_date = '' }
    connect = [ordered]@{ rc = $null; diag = '' }
    functions = @()
    info = [ordered]@{}
    catalog = [ordered]@{}
  }
  if ($dll -and (Test-Path $dll)) {
    $snap.dll.sha256 = (Get-FileHash -Algorithm SHA256 $dll).Hash.ToLowerInvariant()
    $snap.dll.file_version = (Get-Item $dll).VersionInfo.FileVersion
    $snap.dll.file_date = (Get-Item $dll).LastWriteTime.ToString('yyyy-MM-dd HH:mm')
  }
  $cs = "DRIVER={$name};DATABASE=$Database;ACCESS=READONLY;"
  [OdbcCaps]::LastDiag = ''
  $rc = [OdbcCaps]::Connect($cs)
  $snap.connect.rc = [int]$rc
  $snap.connect.diag = [OdbcCaps]::LastDiag
  if ($rc -ne 0 -and $rc -ne 1) {
    Write-Host "[$f] connect failed rc=$rc $([OdbcCaps]::LastDiag)"
    $failed = $true
  } else {
    $frc = 0
    $snap.functions = @([OdbcCaps]::Functions([ref]$frc))
    $snap.functions_rc = [int]$frc
    foreach ($k in $infoIds.Keys) {
      $id = $infoIds[$k][0]; $kind = $infoIds[$k][1]
      $irc = 0; $len = 0
      [OdbcCaps]::LastDiag = ''
      $bytes = [OdbcCaps]::Info([uint16]$id, [ref]$irc, [ref]$len)
      $val = $null
      if ($irc -eq 0 -or $irc -eq 1) {
        switch ($kind) {
          'str' { $val = [Text.Encoding]::Unicode.GetString($bytes, 0, [Math]::Max(0, [int]$len)).TrimEnd([char]0) }
          'u16' { $val = [int][BitConverter]::ToUInt16($bytes, 0) }
          'u32' { $val = [long][BitConverter]::ToUInt32($bytes, 0) }
        }
      }
      $snap.info[$k] = [ordered]@{ id = $id; kind = $kind; rc = [int]$irc; value = $val; diag = [OdbcCaps]::LastDiag }
    }
    $snap.catalog.tables_rows = [OdbcCaps]::CountRows('tables')
    $snap.catalog.typeinfo_rows = [OdbcCaps]::CountRows('typeinfo')
    [OdbcCaps]::Disconnect()
    Write-Host ("[{0}] {1} functions, {2} info ids, {3} tables, {4} types, dll {5}" -f $f, $snap.functions.Count, $snap.info.Count, $snap.catalog.tables_rows, $snap.catalog.typeinfo_rows, $snap.dll.file_version)
  }
  $out = Join-Path $OutDir "installed_$f.json"
  $snap | ConvertTo-Json -Depth 6 | Set-Content -Path $out -Encoding utf8NoBOM
  Write-Host "  -> $out"
}
if ($failed) { exit 1 } else { exit 0 }
