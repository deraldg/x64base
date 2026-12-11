# run_tpcc.ps1 -- TPC-C-derived bundle on Grimwood: own generator, IMPORTSQL load, one terminal,
# SQLite replay as the oracle, TPC-C consistency conditions on both sides.
# Run as a file:  pwsh -NoProfile -File D:\code\ccode\dottalkpp\data\systems\tpcc_derived\scripts\run_tpcc.ps1
# Options: -W 1 (warehouses), -Txns 100 (W-sized run), -MiniTxns 200 (smoke-size run first).
# What it does (no git command, no build, no commit, no push):
#   1. Copies build\src\Release\dottalkpp.exe and its DLLs to dottalkpp\perf_tpcc_engine (one level
#      under dottalkpp\, so the engine's walk up for 'data' finds dottalkpp\data). Removed at the end.
#   2. For the mini size, then for W: generate feeds, engine build (IMPORTSQL, CDX tags, BUILDLMDB),
#      snapshot the loaded tables, load the SQLite copy, consistency check on the engine (this is
#      also the probe that the engine answers statements over a pipe on Windows; 120 s limit),
#      run the same seeded transactions on SQLite and on the engine, replay-compare them.
#   3. Copies summaries and reports to dottalkpp\data\systems\tpcc_derived\w<N>\proofs\.
param([int]$W = 1, [int]$Txns = 100, [int]$MiniTxns = 200)
$ErrorActionPreference = 'Stop'
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$py     = 'D:\code\ccode\.venv312\Scripts\python.exe'
$exe    = 'D:\code\ccode\build\src\Release\dottalkpp.exe'
$eng    = 'D:\code\ccode\dottalkpp\perf_tpcc_engine'
$bundle = 'D:\code\ccode\dottalkpp\data\systems\tpcc_derived'
$tb     = "$bundle\scripts\tpcc_bundle.py"
foreach ($p in $py, $exe, $tb) { if (-not (Test-Path $p)) { throw "missing: $p" } }

function Step([string]$name, [scriptblock]$body) {
    $t = [Diagnostics.Stopwatch]::StartNew(); & $body; $t.Stop()
    Write-Host ("TIMING {0}: {1:N1} s" -f $name, $t.Elapsed.TotalSeconds)
}

function Run-Size([string[]]$size, [string]$tag, [int]$n, [string]$e) {
    $wdir = Join-Path $bundle $tag
    Write-Host "==== $tag ===="
    Step "$tag generate" { & $py -I $tb gen @size; if ($LASTEXITCODE -ne 0) { throw 'generate failed' } }
    foreach ($d in 'dbf', 'indexes', 'lmdb', 'pristine') { if (Test-Path "$wdir\$d") { Remove-Item -Recurse -Force "$wdir\$d" } }
    New-Item -ItemType Directory -Force "$wdir\proofs" | Out-Null
    $log = "$wdir\proofs\build_transcript.txt"
    Step "$tag engine build (IMPORTSQL + tags + LMDB)" {
        Push-Location D:\code\ccode\dottalkpp\data
        try { & $e --script "systems\tpcc_derived\$tag\scripts\build.dts" *> $log } finally { Pop-Location }
    }
    $contract = Get-Content -Raw "$wdir\tpcc_contract.json" | ConvertFrom-Json
    $text = Get-Content -Raw $log
    $imported = [regex]::Matches($text, 'Rows imported: (\d+)') | ForEach-Object { [int]$_.Groups[1].Value }
    $want = $contract.tables.PSObject.Properties | ForEach-Object { [int]$_.Value.rows }
    if (($imported -join ',') -ne ($want -join ',')) { throw "row counts differ: imported $($imported -join ',') vs contract $($want -join ','); read $log" }
    $lmdb = ([regex]::Matches($text, 'BUILDLMDB: done OK')).Count
    if ($lmdb -ne 9) { throw "BUILDLMDB finished $lmdb of 9; read $log" }
    Write-Host ("BUILD OK: 9 tables, {0:N0} rows, 9 LMDB envs" -f ($imported | Measure-Object -Sum).Sum)
    & $py -I $tb snapshot @size; if ($LASTEXITCODE -ne 0) { throw 'snapshot failed' }
    Step "$tag sqlite load" { & $py -I $tb sqlite @size; if ($LASTEXITCODE -ne 0) { throw 'sqlite load failed' } }
    Step "$tag engine consistency (pipe probe)" {
        & $py -I $tb check @size --backend engine --engine $e --timeout 120 *> "$wdir\proofs\check_engine_loaded.txt"
        Get-Content "$wdir\proofs\check_engine_loaded.txt" | ForEach-Object { '  ' + $_ }
        if ($LASTEXITCODE -ne 0) { throw "engine check failed; read $wdir\proofs\check_engine_loaded.txt" }
    }
    Step "$tag run sqlite ($n transactions)" {
        & $py -I $tb run @size --backend sqlite --txns $n *> "$wdir\proofs\run_sqlite.txt"
        Get-Content "$wdir\proofs\run_sqlite.txt" | Select-Object -First 8 | ForEach-Object { '  ' + $_ }
    }
    Step "$tag run engine ($n transactions)" {
        & $py -I $tb run @size --backend engine --engine $e --txns $n *> "$wdir\proofs\run_engine.txt"
        Get-Content "$wdir\proofs\run_engine.txt" | ForEach-Object { '  ' + $_ }
    }
    $runs = Get-ChildItem "$wdir\runs" -Directory | Sort-Object Name
    $re = ($runs | Where-Object Name -like 'engine_*' | Select-Object -Last 1).FullName
    $rs = ($runs | Where-Object Name -like 'sqlite_*' | Select-Object -Last 1).FullName
    & $py -I $tb replay $re $rs *> "$wdir\proofs\replay.txt"
    Get-Content "$wdir\proofs\replay.txt" | ForEach-Object { '  ' + $_ }
    Copy-Item "$re\summary.json" "$wdir\proofs\summary_engine.json" -Force
    Copy-Item "$rs\summary.json" "$wdir\proofs\summary_sqlite.json" -Force
}

try {
    New-Item -ItemType Directory -Force $eng | Out-Null
    Copy-Item $exe $eng -Force
    Get-ChildItem (Split-Path $exe) -Filter *.dll | Copy-Item -Destination $eng -Force
    $e = Join-Path $eng 'dottalkpp.exe'
    Write-Host ("engine copy: built {0}" -f (Get-Item $exe).LastWriteTime)
    Run-Size @('--w', '1', '--mini') 'w1_mini' $MiniTxns $e
    Run-Size @('--w', "$W") "w$W" $Txns $e
}
finally {
    if (Test-Path $eng) { Remove-Item -Recurse -Force $eng }
}
Write-Host "Proofs: $bundle\w1_mini\proofs and $bundle\w$W\proofs"
