# run_tpch.ps1 -- TPC-H-derived bundle on Grimwood: DuckDB generates, IMPORTSQL loads, DuckDB is the oracle.
# Run as a file:  pwsh -NoProfile -File D:\code\ccode\dottalkpp\data\systems\tpch_derived\scripts\run_tpch.ps1 -SF 0.01
# Writes only under dottalkpp\data\systems\tpch_derived\sf<X_Y>\ (generated, gitignored except the
# contract and proofs). Commits nothing, touches no engine file.
param([string]$SF = '0.01')
$ErrorActionPreference = 'Stop'
Set-Location D:\code\ccode
$py     = 'D:\code\ccode\.venv312\Scripts\python.exe'
$duck   = 'C:\Users\deral\AppData\Local\duckdb\cli\2.0.1\duckdb.exe'
$bundle = 'D:\code\ccode\dottalkpp\data\systems\tpch_derived'
$tag    = 'sf' + $SF.Replace('.', '_')
$sfdir  = Join-Path $bundle $tag
foreach ($p in $py, $duck, "$bundle\scripts\tpch_bundle.py") { if (-not (Test-Path $p)) { throw "missing: $p" } }
function Step([string]$name, [scriptblock]$body) {
    $t = [Diagnostics.Stopwatch]::StartNew(); & $body; $t.Stop()
    Write-Host ("TIMING {0}: {1:N1} s" -f $name, $t.Elapsed.TotalSeconds)
}
# 1. Generate: DuckDB dbgen -> pipe feeds, schema JSON, build.dts, open.dts, tpch_contract.json.
#    The first run downloads DuckDB's tpch extension once (extensions.duckdb.org).
Step 'generate (DuckDB dbgen + feeds)' {
    & $py -I "$bundle\scripts\tpch_bundle.py" gen --sf $SF --duckdb $duck
    if ($LASTEXITCODE -ne 0) { throw 'generate failed' }
}
# 2. Build: DDL CREATE, IMPORTSQL, CDX tags, BUILDLMDB for the 8 tables, through datarun (newest built engine).
foreach ($d in 'proofs', 'dbf', 'indexes', 'lmdb') { New-Item -ItemType Directory -Force (Join-Path $sfdir $d) | Out-Null }
$log = "$sfdir\proofs\build_transcript.txt"
Step 'engine build (IMPORTSQL + indexes)' {
    pwsh -NoProfile -File .\datarun.ps1 -CommandLines "DOTSCRIPT systems/tpch_derived/$tag/scripts/build.dts" *> $log
}
# Every table must import exactly the rows DuckDB wrote, and every LMDB build must finish.
$contract = Get-Content -Raw "$sfdir\tpch_contract.json" | ConvertFrom-Json
$text = Get-Content -Raw $log
$imported = [regex]::Matches($text, 'Rows imported: (\d+)') | ForEach-Object { [int]$_.Groups[1].Value }
$want = $contract.tables.PSObject.Properties | ForEach-Object { [int]$_.Value.rows }
if (($imported -join ',') -ne ($want -join ',')) { throw "row counts differ: imported $($imported -join ',') vs contract $($want -join ','); read $log" }
$lmdb = ([regex]::Matches($text, 'BUILDLMDB: done OK')).Count
if ($lmdb -ne 8) { throw "BUILDLMDB finished $lmdb of 8; read $log" }
Write-Host ("BUILD OK: 8 tables, {0:N0} rows, 8 LMDB envs" -f ($imported | Measure-Object -Sum).Sum)
# 3. Oracle: each query through SQLSEL (one engine run) and DuckDB; rows compared as multisets.
#    Correctness is pass/fail; timings get the four-question write-up, never "failure".
Step 'oracle' {
    & $py -I "$bundle\scripts\tpch_bundle.py" oracle --sf $SF --duckdb $duck
}
Write-Host "Report: $sfdir\proofs\oracle_report.txt"
