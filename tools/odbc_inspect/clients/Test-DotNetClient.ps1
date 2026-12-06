# @dottalk.file v1
# subsystem: bindings
# layer: test
# owns: System.Data.Odbc client checks using process-local registration
# project: project.x64base.odbc
# lane: AIF-177
# owner: member.derald
# status: experimental
# entry: pwsh -File tools/odbc_inspect/clients/Test-DotNetClient.ps1 -Dll build-odbc-inspect/odbc/Release/x64base_odbc.dll -Data C:/ProgramData/x64base/odbc/sample -Out dotnet-client.log
# invoked_by: manual
param([Parameter(Mandatory)][string]$Dll, [Parameter(Mandatory)][string]$Data, [Parameter(Mandatory)][string]$Out)
# WM-11 (AIF-177): .NET System.Data.Odbc against the x64base driver.
# The driver is registered only inside this process (the harness's
# registry-view trick), so the build under test is exactly $Dll.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Data
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
public static class Wm11RegView {
  [DllImport("advapi32.dll", CharSet=CharSet.Unicode)] static extern int RegCreateKeyExW(IntPtr hKey, string sub, int r, string cls, int opt, int sam, IntPtr sa, out IntPtr res, out int disp);
  [DllImport("advapi32.dll", CharSet=CharSet.Unicode)] static extern int RegSetValueExW(IntPtr hKey, string name, int r, int type, string data, int cb);
  [DllImport("advapi32.dll")] static extern int RegOverridePredefKey(IntPtr hKey, IntPtr hNew);
  [DllImport("advapi32.dll")] static extern int RegCloseKey(IntPtr hKey);
  [DllImport("advapi32.dll", CharSet=CharSet.Unicode)] static extern int RegDeleteTreeW(IntPtr hKey, string sub);
  static readonly IntPtr HKCU = new IntPtr(unchecked((int)0x80000001));
  static readonly IntPtr HKLM = new IntPtr(unchecked((int)0x80000002));
  static IntPtr root = IntPtr.Zero; static string path;
  public static void Install(string driverName, string dllPath) {
    path = @"Software\x64base\ODBCInspection\" + Guid.NewGuid().ToString("N");
    int disp; IntPtr entry;
    if (RegCreateKeyExW(HKCU, path, 0, null, 1, 0xF003F, IntPtr.Zero, out root, out disp) != 0) throw new Exception("scratch key");
    if (RegCreateKeyExW(root, @"SOFTWARE\ODBC\ODBCINST.INI\" + driverName, 0, null, 1, 0xF003F, IntPtr.Zero, out entry, out disp) != 0) throw new Exception("driver key");
    RegSetValueExW(entry, "Driver", 0, 1, dllPath, (dllPath.Length + 1) * 2); RegCloseKey(entry);
    if (RegOverridePredefKey(HKLM, root) != 0) throw new Exception("HKLM view");
    if (RegOverridePredefKey(HKCU, root) != 0) throw new Exception("HKCU view");
  }
  public static void Remove() {
    RegOverridePredefKey(HKCU, IntPtr.Zero); RegOverridePredefKey(HKLM, IntPtr.Zero);
    if (root != IntPtr.Zero) { RegCloseKey(root); root = IntPtr.Zero; RegDeleteTreeW(HKCU, path); }
  }
}
'@
$null = [System.Data.Odbc.OdbcConnection]::new()
$drv = 'x64base-odbc-wm11'
$cs = "DRIVER={$drv};DATABASE={$Data};ACCESS=READWRITE;"
$log = [System.Collections.Generic.List[string]]::new()
function Note([string]$s) { $log.Add($s); Write-Host $s }
function Case([string]$id, [scriptblock]$body) {
    Note "=== $id"
    try { & $body } catch {
        $e = $_.Exception; while ($e.InnerException) { $e = $e.InnerException }
        $state = if ($e -is [System.Data.Odbc.OdbcException]) { ($e.Errors | % { $_.SQLState }) -join ',' } else { '' }
        Note "  EXCEPTION [$state] $($e.GetType().Name): $($e.Message)"
    }
}
function Open { $c = [System.Data.Odbc.OdbcConnection]::new($cs); $c.Open(); $c }
function Scalar($c, [string]$sql, $tx = $null) { $cmd = $c.CreateCommand(); $cmd.CommandText = $sql; if ($tx) { $cmd.Transaction = $tx }; $cmd.ExecuteScalar() }
function Rows($c, [string]$sql, $tx = $null) {
    $cmd = $c.CreateCommand(); $cmd.CommandText = $sql; if ($tx) { $cmd.Transaction = $tx }; $r = $cmd.ExecuteReader(); $out = @()
    while ($r.Read()) { $vals = @(); for ($i = 0; $i -lt $r.FieldCount; $i++) { $v = $r.GetValue($i); $vals += $(if ($v -is [byte[]]) { 'bytes:' + [BitConverter]::ToString($v).Replace('-', '') } else { "$v" }) }; $out += ($vals -join '|') }
    $r.Close(); $out
}

[Wm11RegView]::Install($drv, $Dll)
try {
    Case 'net.connect' {
        $c = Open
        Note "  ServerVersion=$($c.ServerVersion) Driver=$($c.Driver) Database=$($c.Database) DataSource=$($c.DataSource)"
        $c.Close()
    }
    Case 'net.schema-tables' {
        $c = Open; $t = $c.GetSchema('Tables'); Note "  Tables rows: $($t.Rows.Count); first: $(@($t.Rows | Select -First 3 | % { $_['TABLE_NAME'] }) -join ',')"; $c.Close()
    }
    Case 'net.nonquery-rowcount' {
        $c = Open
        $cmd = $c.CreateCommand(); $cmd.CommandText = "UPDATE t_text SET NAME = 'net1' WHERE ID = 1"; Note "  UPDATE 1 row -> $($cmd.ExecuteNonQuery())"
        $cmd.CommandText = "UPDATE t_text SET NAME = 'none' WHERE ID = 999"; Note "  UPDATE 0 rows -> $($cmd.ExecuteNonQuery())"
        Note "  read back: $(Rows $c 'SELECT ID, NAME FROM t_text WHERE ID = 1')"
        $c.Close()
    }
    Case 'net.tx-commit' {
        $c = Open; $tx = $c.BeginTransaction(); Note "  IsolationLevel=$($tx.IsolationLevel)"
        $cmd = $c.CreateCommand(); $cmd.Transaction = $tx; $cmd.CommandText = "UPDATE t_text SET NAME = 'committed' WHERE ID = 1"; Note "  UPDATE -> $($cmd.ExecuteNonQuery())"
        $c2 = Open; Note "  other connection before commit: $(Rows $c2 'SELECT NAME FROM t_text WHERE ID = 1')"; $c2.Close()
        $tx.Commit(); $c.Close()
        $c3 = Open; Note "  after commit, new connection: $(Rows $c3 'SELECT NAME FROM t_text WHERE ID = 1')"; $c3.Close()
    }
    Case 'net.tx-rollback' {
        $c = Open; $tx = $c.BeginTransaction()
        $cmd = $c.CreateCommand(); $cmd.Transaction = $tx; $cmd.CommandText = "UPDATE t_text SET NAME = 'rolledback' WHERE ID = 1"; Note "  UPDATE -> $($cmd.ExecuteNonQuery())"
        Note "  own view inside tx: $(Rows $c 'SELECT NAME FROM t_text WHERE ID = 1' $tx)"
        $tx.Rollback(); Note "  after rollback, same connection: $(Rows $c 'SELECT NAME FROM t_text WHERE ID = 1')"; $c.Close()
    }
    Case 'net.tx-dispose-uncommitted' {
        $c = Open; $tx = $c.BeginTransaction()
        $cmd = $c.CreateCommand(); $cmd.Transaction = $tx; $cmd.CommandText = "UPDATE t_text SET NAME = 'disposed' WHERE ID = 1"; $null = $cmd.ExecuteNonQuery()
        $tx.Dispose(); $c.Close(); [System.Data.Odbc.OdbcConnection]::ReleaseObjectPool()
        $c2 = Open; Note "  after dispose+close: $(Rows $c2 'SELECT NAME FROM t_text WHERE ID = 1')"; $c2.Close()
    }
    foreach ($lvl in 'ReadUncommitted', 'ReadCommitted', 'RepeatableRead', 'Serializable', 'Snapshot') {
        Case "net.tx-isolation-$lvl" {
            $c = Open; $tx = $c.BeginTransaction([System.Data.IsolationLevel]$lvl); Note "  began, IsolationLevel=$($tx.IsolationLevel)"; $tx.Rollback(); $c.Close()
        }
    }
    Case 'net.params-typed' {
        $c = Open; $cmd = $c.CreateCommand()
        $cmd.CommandText = 'INSERT INTO t_date (ID, DAY) VALUES (?, ?)'
        $null = $cmd.Parameters.Add('id', [System.Data.Odbc.OdbcType]::Int); $cmd.Parameters[0].Value = 50
        $null = $cmd.Parameters.Add('d', [System.Data.Odbc.OdbcType]::Date); $cmd.Parameters[1].Value = [datetime]'2024-02-29'
        Note "  INSERT date param -> $($cmd.ExecuteNonQuery())"; Note "  read: $(Rows $c 'SELECT ID, DAY FROM t_date WHERE ID = 50')"
        $cmd2 = $c.CreateCommand(); $cmd2.CommandText = 'INSERT INTO t_date (ID, DAY) VALUES (?, ?)'
        $null = $cmd2.Parameters.AddWithValue('id', 51); $null = $cmd2.Parameters.AddWithValue('d', [datetime]'2024-03-01')
        Note "  INSERT AddWithValue(DateTime) -> $($cmd2.ExecuteNonQuery())"; Note "  read: $(Rows $c 'SELECT ID, DAY FROM t_date WHERE ID = 51')"
        $c.Close()
    }
    Case 'net.params-decimal' {
        $c = Open; $cmd = $c.CreateCommand(); $cmd.CommandText = 'UPDATE t_decimal SET AMOUNT = ? WHERE ID = 1'
        $null = $cmd.Parameters.AddWithValue('a', [decimal]'12.34'); Note "  UPDATE decimal param -> $($cmd.ExecuteNonQuery())"
        Note "  read: $(Rows $c 'SELECT * FROM t_decimal WHERE ID = 1')"; $c.Close()
    }
    Case 'net.params-binary-memo' {
        $c = Open; $cmd = $c.CreateCommand(); $cmd.CommandText = 'UPDATE t_blob_small SET NOTES = ? WHERE ID = 1'
        $p = $cmd.Parameters.Add('b', [System.Data.Odbc.OdbcType]::Image); $p.Value = [byte[]](0, 1, 2, 0, 255)
        Note "  UPDATE Image param -> $($cmd.ExecuteNonQuery())"; Note "  read: $(Rows $c 'SELECT ID, NOTES FROM t_blob_small')"; $c.Close()
    }
    Case 'net.params-long-text' {
        $c = Open; $cmd = $c.CreateCommand(); $cmd.CommandText = 'UPDATE t_memo SET NOTES = ? WHERE ID = 1'
        $p = $cmd.Parameters.Add('t', [System.Data.Odbc.OdbcType]::NText); $p.Value = ('x' * 50000)
        Note "  UPDATE NText 50000 -> $($cmd.ExecuteNonQuery())"; Note "  read length: $((Scalar $c 'SELECT NOTES FROM t_memo WHERE ID = 1').Length)"; $c.Close()
    }
    Case 'net.adapter-commandbuilder' {
        $c = Open
        $da = [System.Data.Odbc.OdbcDataAdapter]::new('SELECT ID, NAME FROM t_text', $c)
        $cb = [System.Data.Odbc.OdbcCommandBuilder]::new($da)
        $dt = [System.Data.DataTable]::new(); $null = $da.Fill($dt); Note "  filled $($dt.Rows.Count) rows; PK columns: $($dt.PrimaryKey.Count)"
        try { Note "  update command: $($cb.GetUpdateCommand().CommandText)" } catch { Note "  GetUpdateCommand: $($_.Exception.InnerException.Message ?? $_.Exception.Message)" }
        $dt.Rows[0]['NAME'] = 'adapter'
        Note "  da.Update -> $($da.Update($dt))"; Note "  read: $(Rows $c 'SELECT ID, NAME FROM t_text WHERE ID = 1')"; $c.Close()
    }
    Case 'net.adapter-fill-schema-key' {
        $c = Open
        $da = [System.Data.Odbc.OdbcDataAdapter]::new('SELECT * FROM t_primary', $c); $da.MissingSchemaAction = 'AddWithKey'
        $dt = [System.Data.DataTable]::new(); $null = $da.Fill($dt); Note "  t_primary rows $($dt.Rows.Count); PrimaryKey: $(@($dt.PrimaryKey | % ColumnName) -join ',')"; $c.Close()
    }
    Case 'net.datetime-midnight-into-date' {
        $c = Open; $cmd = $c.CreateCommand(); $cmd.CommandText = 'INSERT INTO t_date (ID, DAY) VALUES (?, ?)'
        $null = $cmd.Parameters.AddWithValue('id', 52); $null = $cmd.Parameters.AddWithValue('d', [datetime]'2024-03-01')
        Note "  AddWithValue(DateTime midnight) into D -> $($cmd.ExecuteNonQuery())"; Note "  read: $(Rows $c 'SELECT ID, DAY FROM t_date WHERE ID = 52')"; $c.Close()
    }
    Case 'net.datetime-time-into-date' {
        $c = Open; $cmd = $c.CreateCommand(); $cmd.CommandText = 'INSERT INTO t_date (ID, DAY) VALUES (?, ?)'
        $null = $cmd.Parameters.AddWithValue('id', 53); $null = $cmd.Parameters.AddWithValue('d', [datetime]'2024-03-01 10:30:00')
        Note "  AddWithValue(DateTime 10:30) into D -> $($cmd.ExecuteNonQuery())"; $c.Close()
    }
    Case 'net.datetime-into-stamp' {
        $c = Open; $cmd = $c.CreateCommand(); $cmd.CommandText = 'UPDATE t_stamp SET STAMP = ? WHERE ID = 1'
        $null = $cmd.Parameters.AddWithValue('d', [datetime]'2024-03-01 10:30:15')
        Note "  AddWithValue(DateTime 10:30:15) into T -> $($cmd.ExecuteNonQuery())"; $c.Close()
    }
    Case 'net.datetime-fraction-into-stamp' {
        $c = Open; $cmd = $c.CreateCommand(); $cmd.CommandText = 'UPDATE t_stamp SET STAMP = ? WHERE ID = 1'
        $null = $cmd.Parameters.AddWithValue('d', [datetime]::new(2024, 3, 1, 10, 30, 15, 250))
        Note "  AddWithValue(DateTime .250) into T -> $($cmd.ExecuteNonQuery())"; $c.Close()
    }
    Case 'net.commandbuilder-keyed' {
        $c = Open
        $da = [System.Data.Odbc.OdbcDataAdapter]::new('SELECT CODE, ID FROM t_primary', $c)
        $cb = [System.Data.Odbc.OdbcCommandBuilder]::new($da)
        $dt = [System.Data.DataTable]::new(); $null = $da.Fill($dt)
        Note "  update command: $($cb.GetUpdateCommand().CommandText)"
        Note "  insert command: $($cb.GetInsertCommand().CommandText)"
        Note "  delete command: $($cb.GetDeleteCommand().CommandText)"
        $dt.Rows[0]['CODE'] = 'AA'
        # The new row has no ID: the file mints it at row creation (WM-11), so
        # the table is refilled to learn it before the row is deleted, as an
        # application without an identity callback does.
        $nr = $dt.NewRow(); $nr['CODE'] = 'C'; $dt.Rows.Add($nr)
        Note "  da.Update (1 change, 1 new) -> $($da.Update($dt))"
        Note "  read: $((Rows $c 'SELECT CODE, ID FROM t_primary') -join ' ; ')"
        $dt.Clear(); $null = $da.Fill($dt)
        ($dt.Rows | Where-Object { $_['CODE'] -eq 'C' }).Delete(); Note "  da.Update (1 delete) -> $($da.Update($dt))"
        Note "  read: $((Rows $c 'SELECT CODE, ID FROM t_primary') -join ' ; ')"; $c.Close()
    }
    Case 'net.commandbuilder-expression-column' {
        $c = Open
        $cmd = $c.CreateCommand(); $cmd.CommandText = 'SELECT ID, UPPER(NAME) AS UNAME FROM t_text'; $r = $cmd.ExecuteReader([System.Data.CommandBehavior]::KeyInfo)
        $st = $r.GetSchemaTable(); $r.Close()
        foreach ($row in $st.Rows) { Note "  $($row['ColumnName']): BaseTable=$($row['BaseTableName']) BaseColumn=$($row['BaseColumnName']) ReadOnly=$($row['IsReadOnly']) Key=$($row['IsKey'])" }
        $c.Close()
    }
    Case 'net.pooling-reopen' {
        for ($k = 0; $k -lt 3; $k++) { $c = Open; $null = Scalar $c 'SELECT COUNT(*) FROM t_text'; $c.Close() }
        Note '  three open/close cycles with pooling on'
    }
} finally {
    [Wm11RegView]::Remove()
    $log | Set-Content $Out
}
