# run_tpce.ps1 -- TPC-E-derived read-only bundle (V1) on Grimwood.
# Derived from TPC-E; not comparable to TPC results. TPC-E is a trademark of the TPC.
# Run as a file:  pwsh -NoProfile -File D:\code\ccode\dottalkpp\data\systems\tpce_derived\scripts\run_tpce.ps1
# Run ONE check at a time: two runs share the data root.
#
# Options:
#   -Standin           no EGen: made-up stand-in data (a Windows dry run of every step; never a result)
#   -Kit D:\tpc\egen   the EGen kit the owner requested from tpc.org under the TPC EULA (ruling E2)
#   -DataRoot D:\tpc\tpce_data   run folders go here: <DataRoot>\c<Customers>_d<Days> (or standin_...)
#   -Customers 1000 -Days 10     one load unit, 10 initial trade days (ruling E5)
#   -Count 100                   transactions drawn by the seeded input generator
#
# What it does (no git command, no build, no commit, no push, nothing written inside D:\code\ccode
# except a temporary engine copy that is removed at the end):
#   1. Refuses a kit or data folder inside the repository.
#   2. EGen path: finds EGenLoader.exe in the kit, prints its usage into the transcript, then runs
#      it for the chosen size into <run>\flat. Stand-in path: writes made-up flat files instead.
#   3. tpce_bundle.py all: DuckDB loads the flat files; feeds; build.dts (DDL VALIDATE + DDL CREATE
#      from the bundle's schema files, IMPORTSQL, CDX tags, BUILDLMDB) in a direct engine copy;
#      the pydottalk check (SKIPPED if build-pydottalk\python is missing); seeded inputs; the oracle
#      run (load check + six read-only transactions, engine vs DuckDB); the report.
#   4. Prints the report. Proofs stay in <run>\proofs (outside the repository).
param([switch]$Standin, [string]$Kit = 'D:\tpc\egen', [string]$DataRoot = 'D:\tpc\tpce_data',
      [int]$Customers = 1000, [int]$Days = 10, [int]$Count = 100,
      [string]$DuckDb = 'C:\Users\deral\AppData\Local\duckdb\cli\2.0.1\duckdb.exe',
      [string]$PydottalkBin = 'D:\code\ccode\build-pydottalk\python')
$ErrorActionPreference = 'Stop'
$env:GIT_PAGER = 'cat'
$repo   = 'D:\code\ccode'
Set-Location $repo
$py     = "$repo\.venv312\Scripts\python.exe"
$exe    = "$repo\build\src\Release\dottalkpp.exe"
$eng    = "$repo\dottalkpp\perf_tpce_engine"
$tb     = "$repo\dottalkpp\data\systems\tpce_derived\scripts\tpce_bundle.py"
foreach ($p in $py, $exe, $tb, $DuckDb) { if (-not (Test-Path $p)) { throw "missing: $p" } }

function Assert-Outside([string]$path, [string]$what) {
    $full = [IO.Path]::GetFullPath($path)
    if ($full.StartsWith([IO.Path]::GetFullPath($repo), [StringComparison]::OrdinalIgnoreCase)) {
        throw "REFUSED: the $what $full is inside $repo. EGen and its output stay outside every repository (E2, E4b)."
    }
}
Assert-Outside $DataRoot 'data root'
if (-not $Standin) { Assert-Outside $Kit 'EGen kit' }

$tag = if ($Standin) { "standin_c$($Customers)_d$($Days)" } else { "c$($Customers)_d$($Days)" }
$run = Join-Path $DataRoot $tag
$flat = Join-Path $run 'flat'
New-Item -ItemType Directory -Force $run | Out-Null
$log = Join-Path $run 'run_tpce_transcript.txt'
"run_tpce.ps1 $(Get-Date -Format s) tag=$tag" | Set-Content $log

function Step([string]$name, [scriptblock]$body) {
    $t = [Diagnostics.Stopwatch]::StartNew(); & $body; $t.Stop()
    $line = ("TIMING {0}: {1:N1} s" -f $name, $t.Elapsed.TotalSeconds)
    Write-Host $line; Add-Content $log $line
}

if (Test-Path $flat) { Remove-Item -Recurse -Force $flat }
if ($Standin) {
    Step 'stand-in flat files' {
        & $py -I $tb standin --flat $flat --customers $Customers --days $Days
        if ($LASTEXITCODE -ne 0) { throw 'stand-in failed' }
    }
} else {
    if (-not (Test-Path $Kit)) {
        throw "No EGen kit at $Kit. Request the TPC-E tools from tpc.org (TPC EULA), unpack them there, build EGenLoader per the kit's own instructions, then rerun. For a dry run without EGen add -Standin."
    }
    $loader = Get-ChildItem $Kit -Recurse -Filter 'EGenLoader.exe' -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $loader) { throw "EGenLoader.exe not found under $Kit. Build it per the kit's own instructions, then rerun." }
    $flatIn = Get-ChildItem $Kit -Recurse -Directory -Filter 'flat_in' -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $flatIn) { throw "the kit's flat_in folder was not found under $Kit" }
    New-Item -ItemType Directory -Force $flat | Out-Null
    Add-Content $log '---- EGenLoader usage (as printed by this kit) ----'
    & $loader.FullName -h *>> $log
    $egArgs = @('-c', "$Customers", '-t', "$Customers", '-f', '500', '-w', "$Days", '-l', 'FLAT',
              '-i', ($flatIn.FullName + '\'), '-o', ($flat + '\'))
    Add-Content $log ("---- EGenLoader " + ($egArgs -join ' '))
    Write-Host ("EGenLoader " + ($egArgs -join ' '))
    Step 'EGenLoader' {
        & $loader.FullName @egArgs *>> $log
        if ($LASTEXITCODE -ne 0) { throw "EGenLoader exit $LASTEXITCODE; its usage and output are in $log (flags may differ in this kit version)" }
    }
}

try {
    New-Item -ItemType Directory -Force $eng | Out-Null
    Copy-Item $exe $eng -Force
    Get-ChildItem (Split-Path $exe) -Filter *.dll | Copy-Item -Destination $eng -Force
    $e = Join-Path $eng 'dottalkpp.exe'
    Write-Host ("engine copy: built {0}" -f (Get-Item $exe).LastWriteTime)
    $pyd = @()
    if (Test-Path $PydottalkBin) { $pyd = @('--pydottalk-bin', $PydottalkBin) }
    Step 'tpce_bundle all (load, build, pydottalk check, inputs, oracle)' {
        & $py -I $tb all --flat $flat --run $run --engine $e --duckdb $DuckDb --count $Count @pyd *>&1 |
            Tee-Object -FilePath (Join-Path $run 'bundle_output.txt')
        $script:rc = $LASTEXITCODE
    }
}
finally {
    if (Test-Path $eng) { Remove-Item -Recurse -Force $eng }
}
Write-Host ''
Write-Host "BUNDLE EXIT: $rc (1 = a FAIL row or a failed step; GAP rows never fail the run)"
Write-Host "Report: $run\proofs\tpce_report.txt ; oracle rows: $run\proofs\oracle_report.txt ; transcript: $log"
