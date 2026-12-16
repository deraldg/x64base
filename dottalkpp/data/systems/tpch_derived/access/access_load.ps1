# access_load.ps1 -- Access-native loader for tpch_access.py (build --loader access).
# Runs a hidden Access.Application (COM, pwsh x64) and executes a JSON plan of timed steps INSIDE Access
# (CurrentDb), where the Text ISAM works; the Access ODBC driver refuses it on this machine (FIXES.md 3, 4).
#   pwsh -NoProfile -File access_load.ps1 -Plan plan.json -Out result.json
# Step kinds:
#   exec      : CurrentDb.Execute(sql, dbFailOnError)
#   exec_on   : DBEngine.OpenDatabase(db).Execute(sql, dbFailOnError)   (indexes in a split-off file)
#   create_db : DBEngine.CreateDatabase(db, dbLangGeneral, dbVersion120)  (an extra, empty .accdb)
#   link      : DoCmd.TransferDatabase acLink "Microsoft Access", db, acTable, source, dest
# Always Quits Access, releases COM, and reports any MSACCESS.EXE still running.
param([Parameter(Mandatory)][string]$Plan, [Parameter(Mandatory)][string]$Out)
$ErrorActionPreference = 'Stop'
$p = Get-Content $Plan -Raw | ConvertFrom-Json
$res = [ordered]@{ ok = $false; steps = @(); error = $null; failed_step = $null }
$before = @(Get-Process MSACCESS -ErrorAction SilentlyContinue | ForEach-Object Id)
$app = $null
try {
    if (Test-Path $p.db) { Remove-Item $p.db -Force }
    $app = New-Object -ComObject Access.Application
    $app.Visible = $false
    $app.NewCurrentDatabase($p.db)
    $app.DBEngine.SetOption(62, [int]$p.max_locks)   # dbMaxLocksPerFile, this session only
    foreach ($s in $p.steps) {
        $sw = [Diagnostics.Stopwatch]::StartNew()
        try {
            switch ($s.kind) {
                'exec'      { $app.CurrentDb().Execute($s.sql, 128) }
                'exec_on'   { $o = $app.DBEngine.OpenDatabase($s.db, $true); try { $o.Execute($s.sql, 128) } finally { $o.Close() } }
                'create_db' { if (Test-Path $s.db) { Remove-Item $s.db -Force }
                              $n = $app.DBEngine.CreateDatabase($s.db, ';LANGID=0x0409;CP=1252;COUNTRY=0', 128); $n.Close() }
                'link'      { $app.DoCmd.TransferDatabase(2, 'Microsoft Access', $s.db, 0, $s.source, $s.dest) }
                default     { throw "unknown step kind $($s.kind)" }
            }
        } catch {
            $res.failed_step = $s.label
            $res.error = $_.Exception.Message
            $res.steps += [ordered]@{ label = $s.label; seconds = $sw.Elapsed.TotalSeconds; ok = $false;
                                      db_bytes = (Get-Item $p.db).Length }
            throw
        }
        $res.steps += [ordered]@{ label = $s.label; seconds = $sw.Elapsed.TotalSeconds; ok = $true;
                                  db_bytes = (Get-Item $p.db).Length }
        Write-Host ("{0,-40} {1,8:N1} s  {2,8:N1} MiB" -f $s.label, $sw.Elapsed.TotalSeconds, ((Get-Item $p.db).Length / 1MB))
    }
    $res.ok = $true
} catch {
    if (-not $res.error) { $res.error = $_.Exception.Message }
    Write-Host "FAILED at $($res.failed_step): $($res.error)"
} finally {
    if ($app) {
        try { $app.CloseCurrentDatabase() } catch {}
        try { $app.Quit(2) } catch {}                     # acQuitSaveNone
        [void][Runtime.InteropServices.Marshal]::FinalReleaseComObject($app)
        $app = $null
    }
    [GC]::Collect(); [GC]::WaitForPendingFinalizers(); [GC]::Collect()
    $deadline = (Get-Date).AddSeconds(30)
    do {
        $left = @(Get-Process MSACCESS -ErrorAction SilentlyContinue | Where-Object { $before -notcontains $_.Id })
        if (-not $left) { break }
        Start-Sleep -Milliseconds 500
    } while ((Get-Date) -lt $deadline)
    $res.msaccess_left = @($left | ForEach-Object Id)
    if ($left) { Write-Host "WARNING: MSACCESS.EXE still running after Quit: $($res.msaccess_left -join ',')" }
    $res | ConvertTo-Json -Depth 5 | Set-Content $Out -Encoding utf8
}
