# @dottalk.file v1
# subsystem: bindings
# layer: test
# owns: ODBC inspection harness probe runner (child process)
# project: project.x64base.odbc
# lane: AIF-177
# owner: member.derald
# status: experimental
#
# Runs every probe in probes.psd1 against one driver DLL and writes the RAW
# observations as JSON. Verdicts are computed by Invoke-OdbcInspection.ps1.
#
# Registration: Windows only loads a driver named in ODBCINST.INI. Like
# bindings/odbc/tests/connection_test.cpp, this process creates a VOLATILE
# HKCU scratch key holding ODBCINST.INI\<name>\Driver and redirects HKLM/HKCU
# to it with RegOverridePredefKey for THIS PROCESS ONLY. Nothing is installed,
# no DSN is created, and the key is removed on exit (volatile keys also vanish
# at logoff if the process is killed). Run it as its own process; the parent does.
param(
  [Parameter(Mandatory)][string]$Dll,
  [Parameter(Mandatory)][string]$Data,
  [Parameter(Mandatory)][string]$ProbeFile,
  [Parameter(Mandatory)][string]$OutJson,
  [string]$Only = '',
  [string]$FixtureExe = '',  # WM-8b: reads a CNX order back (IndexCheck)
  [ValidateSet('nolmdb','lmdb')][string]$Flavor = 'nolmdb',   # WM-14: probes with Flavor= run only on that driver
  [string]$CliExe = '',      # WM-14: the LMDB-mode CLI, for CliSetup / CliCheck
  [int]$KeepRows = 0,        # AIF-196 step 4: rows kept per result (0 = the probe's own 20)
  [string]$CascadeOracle = '' # 2026-12-07: JSON of oracle row counts for the Cascade probes (Root='cascade')
)
$ErrorActionPreference = 'Stop'
# AIF-203: Windows test that also works in Windows PowerShell 5.1 (no $IsWindows there).
$onWin = [Environment]::OSVersion.Platform -eq [PlatformID]::Win32NT
if (-not [Environment]::Is64BitProcess) { throw 'OdbcProbeRunner.ps1 must run in 64-bit PowerShell (the driver is x64).' }

Add-Type -AssemblyName System.Data
Add-Type -Path (Join-Path $PSScriptRoot 'OdbcProbe.cs')
if ($KeepRows -gt 0) { [OdbcProbe]::MaxKeptRows = $KeepRows }
if ($onWin) {
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
public static class OdbcRegView {
  [DllImport("kernel32.dll")] public static extern uint GetACP();
  [DllImport("advapi32.dll", CharSet=CharSet.Unicode)] static extern int RegCreateKeyExW(IntPtr hKey, string sub, int r, string cls, int opt, int sam, IntPtr sa, out IntPtr res, out int disp);
  [DllImport("advapi32.dll", CharSet=CharSet.Unicode)] static extern int RegSetValueExW(IntPtr hKey, string name, int r, int type, string data, int cb);
  [DllImport("advapi32.dll")] static extern int RegOverridePredefKey(IntPtr hKey, IntPtr hNew);
  [DllImport("advapi32.dll")] static extern int RegCloseKey(IntPtr hKey);
  [DllImport("advapi32.dll", CharSet=CharSet.Unicode)] static extern int RegDeleteTreeW(IntPtr hKey, string sub);
  [DllImport("advapi32.dll", CharSet=CharSet.Unicode)] static extern int RegDeleteKeyW(IntPtr hKey, string sub);
  static readonly IntPtr HKCU = new IntPtr(unchecked((int)0x80000001));
  static readonly IntPtr HKLM = new IntPtr(unchecked((int)0x80000002));
  static IntPtr root = IntPtr.Zero; static string path;
  public static string Path { get { return path; } }
  public static void Install(string driverName, string dllPath) {
    path = @"Software\x64base\ODBCInspection\" + Guid.NewGuid().ToString("N");
    int disp; IntPtr entry;
    if (RegCreateKeyExW(HKCU, path, 0, null, 1 /*VOLATILE*/, 0xF003F, IntPtr.Zero, out root, out disp) != 0) throw new Exception("scratch key");
    if (disp != 1) throw new Exception("scratch key collision");
    if (RegCreateKeyExW(root, @"SOFTWARE\ODBC\ODBCINST.INI\" + driverName, 0, null, 1, 0xF003F, IntPtr.Zero, out entry, out disp) != 0) throw new Exception("driver key");
    RegSetValueExW(entry, "Driver", 0, 1 /*REG_SZ*/, dllPath, (dllPath.Length + 1) * 2); RegCloseKey(entry);
    if (RegOverridePredefKey(HKLM, root) != 0) throw new Exception("HKLM view");
    if (RegOverridePredefKey(HKCU, root) != 0) throw new Exception("HKCU view");
  }
  public static void Remove() {
    RegOverridePredefKey(HKCU, IntPtr.Zero); RegOverridePredefKey(HKLM, IntPtr.Zero);
    if (root != IntPtr.Zero) { RegCloseKey(root); root = IntPtr.Zero; RegDeleteTreeW(HKCU, path); }
    RegDeleteKeyW(HKCU, @"Software\x64base\ODBCInspection");   // only succeeds when empty (another run may own a sibling)
  }
}
'@
} else {
# AIF-203 L4: unixODBC reads driver registrations from $ODBCSYSINI/$ODBCINSTINI.
# The same API as the Windows view: a fresh directory holding odbcinst.ini,
# named through the process environment (libc setenv: .NET's own environment
# copy is not what libodbc reads), removed on exit. Nothing in /etc or $HOME
# is read or changed. "ANSI" on Linux is the locale's UTF-8 (code page 65001).
Add-Type -TypeDefinition @'
using System; using System.IO; using System.Runtime.InteropServices;
public static class OdbcRegView {
  [DllImport("libc", CharSet=CharSet.Ansi)] static extern int setenv(string name, string value, int overwrite);
  [DllImport("libc", CharSet=CharSet.Ansi)] static extern int unsetenv(string name);
  public static uint GetACP() { return 65001; }
  static string path;
  public static string Path { get { return path; } }
  public static void Install(string driverName, string dll) {
    path = System.IO.Path.Combine(System.IO.Path.GetTempPath(), "x64base-odbc-inspection-" + Guid.NewGuid().ToString("N"));
    Directory.CreateDirectory(path);
    File.WriteAllText(System.IO.Path.Combine(path, "odbcinst.ini"), "[" + driverName + "]\nDriver=" + dll + "\n");
    File.WriteAllText(System.IO.Path.Combine(path, "odbc.ini"), "");
    if (setenv("ODBCSYSINI", path, 1) != 0 || setenv("ODBCINSTINI", "odbcinst.ini", 1) != 0 ||
        setenv("ODBCINI", System.IO.Path.Combine(path, "odbc.ini"), 1) != 0) throw new Exception("scratch ini environment");
  }
  public static void Remove() {
    unsetenv("ODBCSYSINI"); unsetenv("ODBCINSTINI"); unsetenv("ODBCINI");
    if (path != null && Directory.Exists(path)) Directory.Delete(path, true);
  }
}
'@
}
$null = [System.Data.Odbc.OdbcConnection]::new()   # load .NET ODBC types before the view moves

$driverName = 'x64base-odbc-inspection'
# WM-12: this host's lock host id, as xbase_locks.cpp computes it: "win-" +
# FNV-1a 64 (lower-case hex) of "name:<COMPUTERNAME>|vol:<system volume
# serial, lower-case hex>". No registry: the runner redirects HKLM before the
# driver loads, and an id read from the registry differed between the driver
# and its own crash child (measured 2026-12-05).
function Get-FnvHex([string]$s) {
  $h = [System.Numerics.BigInteger]::Parse('14695981039346656037')
  $mod = [System.Numerics.BigInteger]::Pow(2, 64)
  $prime = [System.Numerics.BigInteger]::Parse('1099511628211')
  foreach ($c in [Text.Encoding]::ASCII.GetBytes($s)) { $h = (($h -bxor $c) * $prime) % $mod }
  $h.ToString('x').TrimStart('0')
}
function Get-ThisHostId {
  if (-not $onWin) {
    # xbase_locks.cpp on Linux: "nix-" + FNV-1a 64 of /etc/machine-id (or
    # /var/lib/dbus/machine-id), else of "name:<uname nodename>".
    foreach ($f in '/etc/machine-id', '/var/lib/dbus/machine-id') {
      if (Test-Path $f) { $m = (Get-Content -Raw $f).Split("`n")[0]; if ($m) { return 'nix-' + (Get-FnvHex $m) } }
    }
    return 'nix-' + (Get-FnvHex ("name:" + [Environment]::MachineName))
  }
  # GetVolumeInformationW directly: WMI does not work once HKLM is redirected.
  if (-not ('WmVol' -as [type])) {
    Add-Type -TypeDefinition 'using System; using System.Runtime.InteropServices; public static class WmVol { [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] public static extern bool GetVolumeInformationW(string root, IntPtr name, int nameLen, out uint serial, IntPtr maxComp, IntPtr flags, IntPtr fs, int fsLen); }'
  }
  $serial = [uint32]0
  [void][WmVol]::GetVolumeInformationW("$($env:SystemDrive)\", [IntPtr]::Zero, 0, [ref]$serial, [IntPtr]::Zero, [IntPtr]::Zero, [IntPtr]::Zero, 0)
  $vol = $serial.ToString('x')
  'win-' + (Get-FnvHex ("name:$($env:COMPUTERNAME)|vol:$vol"))
}function ConnStr([string]$root) { "DRIVER={$driverName};DATABASE={$root};" }
# The repo venv's python (Windows Scripts\python.exe, POSIX bin/python), else python3.
function Get-RepoPython {
  $venv = Join-Path (Split-Path (Split-Path $PSScriptRoot)) '.venv312'
  $c = if ($onWin) { Join-Path $venv 'Scripts/python.exe' } else { Join-Path $venv 'bin/python' }
  if (Test-Path $c) { return $c }
  if (-not $onWin) { $p3 = Get-Command python3 -ErrorAction SilentlyContinue; if ($p3) { return $p3.Source } }
  $c
}
# The constant matrix exceeds the default AST node limit; safe evaluation remains.
$probes = (Import-PowerShellDataFile -Path $ProbeFile -SkipLimitCheck).Probes
if ($Only) { $probes = $probes | Where-Object { $_.Id -like $Only } }
$probes = @($probes | Where-Object { -not $_.Flavor -or $_.Flavor -eq $Flavor })
$present = @{}; Get-ChildItem $Data -Filter *.dbf | ForEach-Object { $present[$_.BaseName.ToLowerInvariant()] = $true }

function Invoke-DotNet($p) {
  $r = [ProbeResult]::new()
  $cn = [System.Data.Odbc.OdbcConnection]::new((ConnStr $Data))
  $cn.add_InfoMessage({ param($s, $e) foreach ($x in $e.Errors) { $r.Diags.Add([ProbeDiag]@{ Phase='InfoMessage'; State=$x.SQLState; Message=$x.Message }) } }.GetNewClosure())
  try {
    $cn.Open(); $r.Calls.Add('OdbcConnection.Open -> OK')
    $cmd = $cn.CreateCommand(); $cmd.CommandText = $p.Sql
    foreach ($spec in @($p.Params)) {
      if (-not $spec) { continue }
      $kind, $text = $spec -split ':', 2
      $prm = switch ($kind) {
        'int'  { [System.Data.Odbc.OdbcParameter]::new('', [System.Data.Odbc.OdbcType]::Int) }
        'char' { [System.Data.Odbc.OdbcParameter]::new('', [System.Data.Odbc.OdbcType]::VarChar) }
        # WM-11: what AddWithValue(DateTime) binds (SQL_C_TYPE_TIMESTAMP).
        'datetime' { [System.Data.Odbc.OdbcParameter]::new('', [System.Data.Odbc.OdbcType]::DateTime) }
        default { throw "unknown .NET parameter kind '$kind'" }
      }
      $prm.Value = switch ($kind) { 'int' { [int]$text } 'datetime' { [datetime]::Parse($text, [Globalization.CultureInfo]::InvariantCulture) } default { $text } }
      $null = $cmd.Parameters.Add($prm)
    }
    $rd = $cmd.ExecuteReader(); $r.Calls.Add('ExecuteReader -> OK'); $r.Rc = 'SQL_SUCCESS'
    try {
      for ($c = 0; $c -lt $rd.FieldCount; $c++) { $r.Columns.Add("$($rd.GetName($c)) $($rd.GetFieldType($c).Name)") }
      $n = 0
      while ($rd.Read()) {
        $n++; $vals = [System.Collections.Generic.List[string]]::new()
        for ($c = 0; $c -lt $rd.FieldCount; $c++) { $vals.Add($(if ($rd.IsDBNull($c)) { 'NULL' } else { "$($rd.GetValue($c))".TrimEnd() })) }
        if ($r.Rows.Count -lt 20) { $r.Rows.Add($vals) }
      }
      $r.RowCount = $n
    } finally { $rd.Close() }
  } catch {
    $ex = $_.Exception; while ($ex -and -not ($ex -is [System.Data.Odbc.OdbcException])) { $ex = $ex.InnerException }
    if (-not $r.Rc) { $r.Rc = 'SQL_ERROR' } else { $r.FetchRc = 'SQL_ERROR' }
    if ($ex) { foreach ($x in $ex.Errors) { $r.Diags.Add([ProbeDiag]@{ Phase='OdbcException'; State=$x.SQLState; Message=$x.Message }) } }
    else { $r.Diags.Add([ProbeDiag]@{ Phase='exception'; State=''; Message=$_.Exception.Message }) }
  } finally { $cn.Close() }
  $r
}

# OdbcConnection.GetSchema(<collection>): .NET's own catalog path (SQLTables,
# SQLColumns) read back through OdbcDataReader, so it also exercises SQLColAttribute.
function Invoke-DotNetSchema($p) {
  $r = [ProbeResult]::new()
  $cn = [System.Data.Odbc.OdbcConnection]::new((ConnStr $Data))
  try {
    $cn.Open(); $r.Calls.Add('OdbcConnection.Open -> OK')
    $t = $cn.GetSchema($p.Collection); $r.Calls.Add("GetSchema($($p.Collection)) -> OK"); $r.Rc = 'SQL_SUCCESS'
    foreach ($c in $t.Columns) { $r.Columns.Add("$($c.ColumnName) $($c.DataType.Name)") }
    foreach ($row in $t.Rows) {
      $vals = [System.Collections.Generic.List[string]]::new()
      foreach ($v in $row.ItemArray) { $vals.Add($(if ($v -is [System.DBNull]) { 'NULL' } else { "$v".TrimEnd() })) }
      if ($r.Rows.Count -lt 20) { $r.Rows.Add($vals) }
    }
    $r.RowCount = $t.Rows.Count
  } catch {
    $ex = $_.Exception; while ($ex -and -not ($ex -is [System.Data.Odbc.OdbcException])) { $ex = $ex.InnerException }
    $r.Rc = 'SQL_ERROR'
    if ($ex) { foreach ($x in $ex.Errors) { $r.Diags.Add([ProbeDiag]@{ Phase='OdbcException'; State=$x.SQLState; Message=$x.Message }) } }
    else { $r.Diags.Add([ProbeDiag]@{ Phase='exception'; State=''; Message=$_.Exception.Message }) }
  } finally { $cn.Close() }
  $r
}

# dml kind (WM-7, AIF-177): a write never touches $Data. The probe's Tables
# (with every sidecar of the same base name) are copied to a scratch folder of
# their own beside it, so the fixture byte guard still covers every read probe.
# WM-14: CliSetup presets. T14: an x64 table with three rows (MILLER 40,
# ANDERSON 10, ZEBRA 30), a CDX with tags SID and LNAME, built in LMDB.
# T14-ONE: the same with the first row only.
$CliPresets = @{
  'T14' = @('CREATE X64 T14 (SID N(8,0), LNAME C(20))', 'APPEND', 'REPLACE SID WITH 40', 'REPLACE LNAME WITH "MILLER"',
            'APPEND', 'REPLACE SID WITH 10', 'REPLACE LNAME WITH "ANDERSON"', 'APPEND', 'REPLACE SID WITH 30',
            'REPLACE LNAME WITH "ZEBRA"', 'CDX CREATE', 'CDX ADDTAG SID', 'CDX ADDTAG LNAME', 'BUILDLMDB AUTO')
  'T14-ONE' = @('CREATE X64 T14 (SID N(8,0), LNAME C(20))', 'APPEND', 'REPLACE SID WITH 40', 'REPLACE LNAME WITH "MILLER"',
                'CDX CREATE', 'CDX ADDTAG SID', 'CDX ADDTAG LNAME', 'BUILDLMDB AUTO')
}
# WM-14: runs the CLI over a scratch folder, as another process. The folder is
# its DBF, INDEXES and LMDB root the way the driver sees a data root: tables in
# it, indexes\<t>.cdx, lmdb\<t>.cdx.d. Returns the output lines.
function Invoke-Cli([string]$scratch, [string[]]$lines, [string]$name, [string]$encoding = 'ascii') {
  if (-not $CliExe -or -not (Test-Path $CliExe)) { throw "CliExe not found: '$CliExe'" }
  $dir = "$scratch-cli"
  New-Item -ItemType Directory -Force $dir | Out-Null
  $dts = Join-Path $dir "$name.dts"
  $head = @('SET ECHO OFF', 'STOP_ON_ERROR OFF', "SET PATH DBF $scratch", "SET PATH INDEXES $(Join-Path $scratch indexes)", "SET PATH LMDB $(Join-Path $scratch lmdb)")
  # 'SEEK? NAME <key>' asks whether the active order finds <key>: the CLI has no
  # FOUND() and leaves EOF() alone on a miss, but SEEK prints "Found at N." or
  # "Not found." Get-CliFlags reads that line after the NAME marker.
  $body = foreach ($l in $lines) {
    if ($l -match '^SEEK\?\s+([A-Z][A-Z0-9_]*)\s+(.+)$') { "? `"SEEKMARK_$($Matches[1])`""; "SEEK $($Matches[2])" } else { $l }
  }
  $sourceText = ($head + @($body) + @('CLOSE ALL', 'QUIT')) -join "`r`n"
  $codec = switch ($encoding) {
    'utf8' { [Text.UTF8Encoding]::new($false) }
    'ansi' { [Text.Encoding]::GetEncoding([int][OdbcRegView]::GetACP()) }
    default { [Text.Encoding]::ASCII }
  }
  [IO.File]::WriteAllText($dts, $sourceText + "`r`n", $codec)
  [IO.File]::WriteAllText((Join-Path $dir "$name.encoding.txt"),
    "script-code-page=$($codec.CodePage); process-ACP=$([OdbcRegView]::GetACP()); bytes=" + [Convert]::ToHexString([IO.File]::ReadAllBytes($dts)))
  Push-Location $dir
  try { $out = @(& $CliExe --script $dts 2>&1 | ForEach-Object { "$_" }) } finally { Pop-Location }
  Set-Content -Path (Join-Path $dir "$name.out.txt") -Value $out -Encoding utf8
  return $out
}
# CliCheck lines print NAME:.T. or NAME:.F.; this collects them as NAME=.T.|...
function Get-CliFlags([string[]]$out) {
  $flags = [System.Collections.Generic.List[string]]::new()
  $pending = $null
  foreach ($line in $out) {
    if ($pending) {
      if ($line -match 'Found at \d+') { $flags.Add("$pending=.T."); $pending = $null; continue }
      if ($line -match 'Not found') { $flags.Add("$pending=.F."); $pending = $null; continue }
    }
    if ($line -match 'SEEKMARK_([A-Z][A-Z0-9_]*)') { $pending = $Matches[1]; continue }
    foreach ($m in [regex]::Matches($line, '\b([A-Z][A-Z0-9_]*):(\.[TF]\.)')) { $flags.Add("$($m.Groups[1].Value)=$($m.Groups[2].Value)") }
  }
  $flags -join '|'
}

# A probe's Env = @{ NAME = 'value' } is set in this process for the probe
# alone and put back after it. The driver reads DOTTALK_ROW_WRITE_LOCKS live
# (GetEnvironmentVariableA on Windows) at each enlistment, so a probe can ask
# for the table-level write rule (record-level is the default since R4).
# On Linux .NET keeps its own copy of the environment, so the native one the
# driver's getenv reads is set through libc as well.
function Set-ProbeEnv([string]$k, $v) {
  [Environment]::SetEnvironmentVariable($k, $v)
  if (-not $onWin) {
    if (-not ('ProbeNativeEnv' -as [type])) {
      Add-Type -TypeDefinition @'
using System.Runtime.InteropServices;
public static class ProbeNativeEnv {
  [DllImport("libc", SetLastError = true)] public static extern int setenv(string name, string value, int overwrite);
  [DllImport("libc", SetLastError = true)] public static extern int unsetenv(string name);
}
'@
    }
    if ($null -eq $v) { [void][ProbeNativeEnv]::unsetenv($k) } else { [void][ProbeNativeEnv]::setenv($k, [string]$v, 1) }
  }
}
function Invoke-WithProbeEnv($p, [scriptblock]$body) {
  if (-not $p.Env) { return & $body }
  $saved = @{}
  foreach ($k in $p.Env.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); Set-ProbeEnv $k ([string]$p.Env[$k]) }
  try { return & $body }
  finally { foreach ($k in $saved.Keys) { Set-ProbeEnv $k $saved[$k] } }
}

function Invoke-Dml($p) {
  $scratch = Join-Path "$Data-write" $p.Id
  New-Item -ItemType Directory -Force $scratch | Out-Null
  foreach ($t in @($p.Tables)) { Get-ChildItem $Data -File | Where-Object { $_.Name -like "$t.*" } | Copy-Item -Destination $scratch }
  # WM-10: CowCheck keeps a copy of the first table's memo store, outside the
  # scratch folder, for the copy-on-write census after the connection closes.
  $dtxBefore = $null
  $growthCowOk = $true
  if ($p.CowCheck) {
    $dtx = Join-Path $scratch "$(@($p.Tables)[0]).dtx"
    if (Test-Path $dtx) { $dtxBefore = "$scratch.dtx-before"; Copy-Item $dtx $dtxBefore -Force }
  }
  # Snapshot before CLI setup as well: G8 REPLACE is a measured write.
  $setupFlags = ''
  if ($p.CliSetup) {
    # A preset name, or the lines themselves; presets share common setup.
    $setup = if ($p.CliSetup -is [string] -and $CliPresets.ContainsKey($p.CliSetup)) { $CliPresets[$p.CliSetup] } else { [string[]]@($p.CliSetup) }
    $setupFlags = Get-CliFlags (Invoke-Cli $scratch $setup 'setup' $(if ($p.CliEncoding) { $p.CliEncoding } else { 'ascii' }))
  }
  $root = $scratch
  if ($p.Unc) {
    if (-not $onWin) { return @{ Skipped = 'UNC paths are a Windows feature (platform row, AIF-203 L4)' } }
    $root = '\\localhost\' + $scratch.Substring(0, 1) + '$' + $scratch.Substring(2)
    if (-not (Test-Path $root)) { return @{ Skipped = "UNC path $root not reachable (admin share off)" } }
  }
  # WM-9 (crash kind): before any connection, a child process writes through
  # the driver's session layer and dies at $p.CrashAt (test-only hook).
  $childExit = -1
  if ($p.CrashAt) {
    $env:X64BASE_ODBC_TEST_CRASH_AT = $p.CrashAt
    try { $null = & $FixtureExe --crash-write $scratch $p.CrashSql 2>&1; $childExit = $LASTEXITCODE }
    finally { Remove-Item Env:X64BASE_ODBC_TEST_CRASH_AT -ErrorAction SilentlyContinue }
  }
  # WM-12: PlantLock = @{ Host='remote'|'here'|'legacy-remote'|'legacy-here' }
  # writes the first table's lock sidecar as another process would: from
  # another host, or from this host, always with a pid that is not alive.
  # 'legacy-*' omits the host lines, as a build before WM-12 wrote it.
  $planted = $null; $plantBody = $null
  if ($p.PlantLock) {
    $planted = Join-Path $scratch "$(@($p.Tables)[0]).dbf.lock"
    # Above any live pid: Windows, and Linux's pid_max ceiling (4194304).
    $deadPid = $(if ($onWin) { 4000000 } else { 4300000 }) + (Get-Random -Maximum 100000)
    $thisHost = if ($onWin) { $env:COMPUTERNAME } else { [Environment]::MachineName }
    $hostName = switch -Wildcard ($p.PlantLock.Host) { '*remote' { 'OTHERHOST' } default { $thisHost } }
    $lines = @('DotTalk++ lock', "owner=${hostName}:${deadPid}:1")
    if ($p.PlantLock.Host -notlike 'legacy-*') {
      $id = if ($p.PlantLock.Host -eq 'here') { Get-ThisHostId } else { 'nix-0123456789abcdef' }
      $lines += "host=$hostName", "hostid=$id"
    }
    $lines += "pid=$deadPid", 'ms=1'
    $plantBody = ($lines -join "`n") + "`n"
    [IO.File]::WriteAllText($planted, $plantBody)
  }
  $access = if ($p.ContainsKey('Access')) { $p.Access } else { 'READWRITE' }
  $cs = "DRIVER={$driverName};DATABASE={$root};" + $(if ($access -ne 'none') { "ACCESS=$access;" } else { '' })
  $before = @{}; Get-ChildItem $scratch -File | ForEach-Object { $before[$_.Name] = (Get-FileHash $_.FullName).Hash }
  $c = [OdbcProbe]::Connect($cs)
  if ($c.Rc -notin 'SQL_SUCCESS', 'SQL_SUCCESS_WITH_INFO') { $x = $c }
  else {
    $steps = [string[]]@($p.Steps)
    $judged = if ($p.Judged) { [int]$p.Judged } else { $steps.Count }
    $check = ConnStr $scratch   # CheckSql, and PEEK: / OTHER: steps
    if ($p.GrowthSteps) {
      $growthCalls = [System.Collections.Generic.List[string]]::new()
      $py = Get-RepoPython
      for ($step = 1; $step -le [int]$p.GrowthSteps; $step++) {
        Copy-Item -LiteralPath (Join-Path $scratch 't_memo.dtx') -Destination "$scratch.growth-before" -Force
        $x = [OdbcProbe]::Dml([string[]]@("UPDATE t_memo SET NOTES = 'growth-$step' WHERE ID = 1"), 1, [string[]]@(), $check, '')
        $growthCalls.Add("growth step=$step rc=$($x.Rc) bytes=$((Get-Item -LiteralPath (Join-Path $scratch 't_memo.dtx')).Length)")
        $stepCensus = @(& $py (Join-Path $PSScriptRoot 'dtx_objects.py') compare "$scratch.growth-before" (Join-Path $scratch 't_memo.dtx') 2>&1)
        if ("$stepCensus" -notmatch 'COPY-ON-WRITE: PASS') { $growthCowOk = $false }
        foreach ($line in $stepCensus) { $growthCalls.Add("growth $step census: $line") }
        if ($x.Rc -notin 'SQL_SUCCESS','SQL_SUCCESS_WITH_INFO') { break }
      }
      foreach ($line in $growthCalls) { $x.Calls.Add($line) }
    } elseif ($p.InterleaveCli) {
      # MW-0: only this probe's copied fixture may be packed or zapped. The
      # first Dml call leaves its transaction alive on the same ODBC handle.
      $table = [string]@($p.Tables)[0]
      $fixtureRoot = [IO.Path]::GetFullPath("$Data-write") + [IO.Path]::DirectorySeparatorChar
      $target = [IO.Path]::GetFullPath((Join-Path $scratch "$table.dbf"))
      if (-not $target.StartsWith($fixtureRoot, [StringComparison]::OrdinalIgnoreCase) -or
          $table -notmatch '^t_mw_[a-z]+$' -or $p.InterleaveCli -notin 'PACK','ZAP' -or
          -not (Test-Path -LiteralPath $target -PathType Leaf)) { throw 'MW-0 STOP: non-fixture PACK/ZAP target' }
      $staged = [OdbcProbe]::Dml([string[]]@($p.StageSteps), @($p.StageSteps).Count, [string[]]@(), $check, '')
      if ($staged.Rc -notin 'SQL_SUCCESS','SQL_SUCCESS_WITH_INFO') { $x = $staged }
      else {
        $py = Get-RepoPython
        $stagedDtx = Join-Path $scratch "$table.dtx"
        $census = @(& $py (Join-Path $PSScriptRoot 'dtx_objects.py') list $stagedDtx 2>&1)
        Copy-Item -LiteralPath $stagedDtx -Destination "$scratch.dtx-staged" -Force
        $cliOut = @(Invoke-Cli $scratch @("USE $table", [string]$p.InterleaveCli) 'interleave')
        $x = [OdbcProbe]::Dml($steps, $judged, [string[]]@(), $check, [string]$p.CheckSql)
        foreach ($line in $staged.Calls) { $x.Calls.Add("stage: $line") }
        foreach ($line in $census) { $x.Calls.Add("staged census: $line") }
        foreach ($line in $cliOut) { $x.Calls.Add("interleaved CLI: $line") }
      }
    } else {
      $x = [OdbcProbe]::Dml($steps, $judged, [string[]]@($p.Params | Where-Object { $_ }), $check, [string]$p.CheckSql)
    }
  }
  [OdbcProbe]::Disconnect()
  $after = @{}; Get-ChildItem $scratch -File | ForEach-Object { $after[$_.Name] = (Get-FileHash $_.FullName).Hash }
  $diff = @($before.Keys + $after.Keys | Sort-Object -Unique | Where-Object { $before[$_] -ne $after[$_] })
  if ($planted) {
    $state = if (-not (Test-Path -LiteralPath $planted)) { 'gone' }
             elseif ([IO.File]::ReadAllText($planted) -ceq $plantBody) { 'kept' } else { 'replaced' }
    $x = $x | Add-Member -NotePropertyName PlantedLock -NotePropertyValue $state -Force -PassThru
    $x.Calls.Add("planted lock ($($p.PlantLock.Host)): $state")
    # The planted file is the probe's own setup, not a table byte.
    $diff = @($diff | Where-Object { $_ -ne (Split-Path $planted -Leaf) })
  }
  $x.TableBytes = if ($diff.Count) { 'changed' } else { 'unchanged' }
  $x.ChildExit = $childExit
  if ($p.CliCheck) {
    $cliOut = Invoke-Cli $scratch ([string[]]@($p.CliCheck)) 'check'
    $flags = Get-CliFlags $cliOut
    $x = $x | Add-Member -NotePropertyName Cli -NotePropertyValue $flags -Force -PassThru
    # The check's own output (after its SETPATH lines), for CliLike.
    $from = [array]::FindLastIndex([string[]]$cliOut, [Predicate[string]]{ param($s) $s -match 'SETPATH: LMDB' })
    $text = (@($cliOut | Select-Object -Skip ($from + 1)) -join ' / ')
    if ($text.Length -gt 4000) { $text = $text.Substring(0, 4000) }
    $x = $x | Add-Member -NotePropertyName CliText -NotePropertyValue $text -Force -PassThru
    $x.Calls.Add("CLI setup: $setupFlags")
    $x.Calls.Add("CLI check: $flags")
  }
  if ($p.CliEncoding) {
    $x.Calls.Add([IO.File]::ReadAllText("$scratch-cli/setup.encoding.txt"))
    $py = Get-RepoPython
    foreach ($line in @(& $py (Join-Path $PSScriptRoot 'memo_payload_evidence.py') (Join-Path $scratch "$(@($p.Tables)[0]).dtx") 2>&1)) { $x.Calls.Add("payload evidence: $line") }
  }
  if ($dtxBefore) {
    $py = Get-RepoPython
    if (-not (Test-Path $py)) { $py = 'python' }
    $census = & $py (Join-Path $PSScriptRoot 'dtx_objects.py') compare $dtxBefore (Join-Path $scratch "$(@($p.Tables)[0]).dtx") 2>&1
    $x.Cow = if ($growthCowOk -and "$census" -match 'COPY-ON-WRITE: PASS') { 'PASS' } else { 'FAIL' }
    foreach ($line in @($census)) { $x.Calls.Add("census: $line") }
  }
  if ($diff.Count) { $x.Calls.Add("files changed: $($diff -join ', ')") }
  # WM-8b: each 'TAG:FIELD' reads FIELD's values in TAG's order from the first
  # table's CNX, as the file stands after the connection closed.
  if ($p.IndexCheck -and $FixtureExe) {
    $t = @($p.Tables)[0]
    $x.IndexOrder = (@($p.IndexCheck) | ForEach-Object {
      $tag, $field = $_ -split ':', 2
      $line = & $FixtureExe --cnx-order (Join-Path $scratch "$t.dbf") (Join-Path $scratch "$t.cnx") $tag $field 2>&1 | Select-Object -Last 1
      "$line" -replace '^ORDER ', ''
    }) -join '|'
  }
  $null = [OdbcProbe]::Connect((ConnStr $Data))
  $x
}

# 2026-12-07 (regression refresh): Cascade ERP row counts against an oracle the
# driver cannot have moved. Invoke-OdbcInspection.ps1 writes the oracle from
# the bundle's SQLite carrier (sqlite/cascade_precision_mfg_erp.sqlite), the
# same authority SQLSEL_CASCADE grades against. One row per table:
# TABLE | ODBC count | oracle count. Note names every table that differs or
# could not be counted, so a single miss fails the probe.
function Invoke-OracleCounts($p) {
  if (-not $CascadeOracle -or -not (Test-Path $CascadeOracle)) { return @{ Skipped = 'no Cascade oracle (sqlite carrier or python missing)' } }
  $oracle = Get-Content $CascadeOracle -Raw | ConvertFrom-Json -AsHashtable
  $x = [ProbeResult]::new(); $x.Columns.Add('table'); $x.Columns.Add('odbc'); $x.Columns.Add('oracle')
  $bad = [System.Collections.Generic.List[string]]::new(); $worst = 'SQL_SUCCESS'
  foreach ($t in @($oracle.Counts.Keys | Sort-Object)) {
    $want = [string]$oracle.Counts[$t]
    $q = [OdbcProbe]::Exec("SELECT COUNT(*) FROM $t", 'wchar')
    $x.Calls.Add("COUNT $t -> $($q.Rc)")
    foreach ($d in $q.Diags) { $x.Diags.Add($d) }
    $got = if ($q.Rc -in 'SQL_SUCCESS','SQL_SUCCESS_WITH_INFO' -and $q.Rows.Count) { "$($q.Rows[0][0])".Trim() } else { $q.Rc }
    if ($q.Rc -eq 'SQL_ERROR') { $worst = 'SQL_ERROR' }
    $x.Rows.Add([System.Collections.Generic.List[string]]@($t, $got, $want))
    if ($got -ne $want) { $bad.Add("$t odbc=$got oracle=$want") }
  }
  $x.Rc = $worst; $x.RowCount = $x.Rows.Count
  if ($bad.Count) { $x.Note = "count differs from the SQLite oracle: $($bad -join '; ')" }
  $x
}
function Test-Present($p) {
  $dir = if ($p.Root) { Join-Path $Data $p.Root } else { $Data }
  @($p.Tables | Where-Object { $_ -and -not (Test-Path (Join-Path $dir "$_.dbf")) })
}

$results = [System.Collections.Generic.List[object]]::new()
[OdbcRegView]::Install($driverName, $Dll)
try {
  $main = [OdbcProbe]::Connect((ConnStr $Data))
  foreach ($p in $probes) {
    $missing = if ($p.Root) { Test-Present $p } else { @($p.Tables | Where-Object { $_ -and -not $present[$_.ToLowerInvariant()] }) }
    if ($p.Root -and -not (Test-Path (Join-Path $Data $p.Root))) { $missing = @("data root '$($p.Root)'") }
    if ($missing.Count) { $results.Add(@{ Id=$p.Id; Skipped="missing fixture table(s): $($missing -join ', ')" }); continue }
    $getAs = if ($p.GetAs) { $p.GetAs } else { 'wchar' }
    # Root (2026-12-07): the probe runs on a connection to a sub-folder of the
    # run's data (cascade = the Cascade ERP copy); the main connection is
    # restored right after it.
    if ($p.Root) { $main = [OdbcProbe]::Connect((ConnStr (Join-Path $Data $p.Root))) }
    $r = switch ($p.Kind) {
      'connect' {
        if ($p.ConnectRoot) {
          $x = [OdbcProbe]::Connect((ConnStr (Join-Path $Data $p.ConnectRoot)))
          $null = [OdbcProbe]::Connect((ConnStr $Data)); $x
        } else { $main }
      }
      'info'      { [OdbcProbe]::Info([uint16[]](6,7,17,18,25), [string[]]('SQL_DRIVER_NAME','SQL_DRIVER_VER','SQL_DBMS_NAME','SQL_DBMS_VER','SQL_DATA_SOURCE_READ_ONLY')) }
      'functions' { if ($p.FunctionIds) { [OdbcProbe]::Functions([uint16[]]@($p.FunctionIds), [string[]]@($p.FunctionNames)) } else { [OdbcProbe]::Functions([uint16[]](11,19,72,6,54,40,65,12,13), [string[]]('SQLExecDirect','SQLPrepare','SQLBindParameter','SQLColAttribute','SQLTables','SQLColumns','SQLPrimaryKeys','SQLExtendedFetch','SQLFetchScroll')) } }
      'scroll'    { [OdbcProbe]::ExecScroll($p.Sql, [int16]$(if ($p.Orientation) { $p.Orientation } else { 1 })) }
      'catalogempty' { [OdbcProbe]::CatalogEmpty([string]$p.Call, [string]$p.Table) }
      'oracle-counts' { Invoke-OracleCounts $p }
      'attr'      { $x = [OdbcProbe]::SetAttr([int]$p.Attr, [long]$p.Value); $null = [OdbcProbe]::Connect((ConnStr $Data)); $x }
      'exec'      { [OdbcProbe]::Exec($p.Sql, $getAs) }
      'prepare'   { [OdbcProbe]::Prepared($p.Sql, [int]$p.Repeat, $getAs) }
      'tables'    { [OdbcProbe]::Tables($(if ($p.Pattern) { $p.Pattern } else { '%' })) }
      'columns'   { [OdbcProbe]::ColumnsOf($p.Table) }
      'nullability' { [OdbcProbe]::NullabilityOf($p.Table) }
      'primarykeys' { [OdbcProbe]::PrimaryKeysOf($p.Table) }
      'specialcolumns' { [OdbcProbe]::SpecialColumnsOf($p.Table, [uint16]$p.SpecialKind) }
      'statistics' { [OdbcProbe]::StatisticsOf($p.Table) }
      'infosweep' { [OdbcProbe]::InfoSweep([uint16[]]@($p.InfoIds)) }
      'typeinfo'  { [OdbcProbe]::TypeInfo([int16]$p.DataType) }
      'stmtattr'  { [OdbcProbe]::StmtAttr([int]$p.Attr, [long]$p.Value, [string]$p.Sql) }
      'params'    { [OdbcProbe]::Params($p.Sql, [string[]]@($p.Params), $getAs) }
      'dotnet-schema' { Invoke-DotNetSchema $p }
      'dotnet'    { Invoke-DotNet $p }
      'dml'       { Invoke-WithProbeEnv $p { Invoke-Dml $p } }
      'crash'     { Invoke-WithProbeEnv $p { Invoke-Dml $p } }
      default     { throw "Unknown probe kind '$($p.Kind)' in $($p.Id)" }
    }
    if ($p.Root) { $main = [OdbcProbe]::Connect((ConnStr $Data)) }
    if ($r -is [hashtable] -and $r.Skipped) { $results.Add(@{ Id=$p.Id; Skipped=$r.Skipped }); continue }
    $results.Add(@{ Id=$p.Id; Rc=$r.Rc; CheckRowCount=$r.CheckRowCount; TableBytes=$r.TableBytes; PlantedLock=$r.PlantedLock; Cli=$r.Cli; CliText=$r.CliText; IndexOrder=$r.IndexOrder; ChildExit=$r.ChildExit; Cow=$r.Cow; Note=$r.Note; FetchRc=$r.FetchRc; Calls=@($r.Calls); RowCount=$r.RowCount
      Columns=@($r.Columns); Rows=@($r.Rows | ForEach-Object { ,@($_) }); ExecutionRowCounts=@($r.ExecutionRowCounts)
      Diags=@($r.Diags | ForEach-Object { @{ Phase=$_.Phase; State=$_.State; Message=$_.Message } }) })
  }
  [OdbcProbe]::Disconnect()
} finally {
  [OdbcRegView]::Remove()
}
$leftover = if ($onWin) { Test-Path ("HKCU:\" + [OdbcRegView]::Path) } else { [OdbcRegView]::Path -and (Test-Path ([OdbcRegView]::Path)) }
@{ ScratchKeyRemoved = (-not $leftover); Results = $results } | ConvertTo-Json -Depth 8 | Set-Content -Path $OutJson -Encoding utf8
