# Copyright (c) 2026 Derald Grimwood
# Licensed under the GNU GPL v3; see LICENSING.md
# Project the ODBC matrix onto JDBC-visible results, without another SQL registry.
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.UTF8Encoding]::new($false)
$matrix = Import-PowerShellDataFile "$PSScriptRoot/../../../../tools/odbc_inspect/probes.psd1" -SkipLimitCheck
foreach ($p in $matrix.Probes) {
    if ($p.Id -notmatch '^(write|txn)\.') { continue }
    $w = $p.Want
    @($p.Id, ($p.Steps -join '|'), ($p.Params -join '|'), $w.State, $w.Rows,
      $p.CheckSql, $w.CheckRows, ($w.First -join '|'), $w.NoState) -join "`t"
}
