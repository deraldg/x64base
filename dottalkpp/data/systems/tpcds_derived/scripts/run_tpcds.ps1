# run_tpcds.ps1 -- TPC-DS-derived bundle: a thin wrapper around the benchmark recipe book (AIF-207, R2).
# Run as a file:  pwsh -NoProfile -File <clone>\dottalkpp\data\systems\tpcds_derived\scripts\run_tpcds.ps1 -SF 0.01
# It cooks recipe RCP.TPCDS.SF<X_Y>.* from tools\recipes\recipes.csv: generate if needed, build with a
# STAGED engine copy (never datarun: the 2026-12-10 launcher trap), oracle against DuckDB, and one row
# per run in the ledger (dottalkpp\data\bench, SYSBENCHRUN/SYSBENCHITEM). The bundle's own report is
# still written to sf<X_Y>\proofs\oracle_report.txt. Commits nothing, touches no engine file.
#   -Rebuild    rebuild the tables first (the old script always did)
#   -Milestone  allow a milestone recipe (large scale factors, owner rule 2026-12-15)
#   -Engine     the built dottalkpp to stage (default: newest under build*\)
#   -DuckDb     the DuckDB CLI (default: X64BASE_DUCKDB, PATH, %LOCALAPPDATA%\duckdb\cli\*)
param([string]$SF = '0.01', [switch]$Rebuild, [switch]$Milestone, [string]$Engine = '', [string]$DuckDb = '')
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..\..\..\..')).Path
$py = Join-Path $root '.venv312\Scripts\python.exe'
if (-not (Test-Path $py)) { $py = (Get-Command python -ErrorAction Stop).Source }
$runner = Join-Path $root 'tools\recipes\run_recipe.py'
$tag = 'SF' + $SF.Replace('.', '_')
$ids = @(& $py -I $runner list | ForEach-Object { ($_ -split '\s+')[0] } | Where-Object { $_ -like "RCP.TPCDS.$tag.*" })
if ($ids.Count -eq 0) {
    throw "no recipe for TPCDS SF $SF in tools\recipes\recipes.csv; add a row there (see tools\recipes\README.md)"
}
$args2 = @('run', $ids[0])
if ($Rebuild) { $args2 += '--rebuild' }
if ($Milestone) { $args2 += '--milestone' }
if ($Engine) { $args2 += @('--engine', $Engine) }
if ($DuckDb) { $args2 += @('--duckdb', $DuckDb) }
Write-Host ("recipe: {0}" -f $ids[0])
& $py -I $runner @args2
exit $LASTEXITCODE
