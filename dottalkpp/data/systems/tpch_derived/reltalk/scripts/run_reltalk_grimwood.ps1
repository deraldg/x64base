# run_reltalk_grimwood.ps1 -- TPC-H-derived queries through RelTalk (REL), on Grimwood, with the
# comparison tag engine. Graded against DuckDB at a tiny scale factor, then the SF1 hop probe.
#
# Run as a file (never pasted):
#   pwsh -NoProfile -File <this file> [-SF 0.001] [-Reltalk <folder holding queries\ and scripts\>] [-SkipProbe]
#
# What it does (writes only under dottalkpp\data\systems\tpch_derived\ and the -Reltalk folder; commits
# nothing, deletes nothing, touches no engine file):
#   1. generates SF<x> with DuckDB if that folder has no DuckDB database yet, and builds it with the tag exe;
#   2. runs run_reltalk.py (22 ports + VARIANT parameter sets, one engine process each, graded vs DuckDB);
#   3. runs probe_sf1_hops.dts on the SF1 tables (read-only) and prints the per-hop times.
# All data, scratch tables and transcripts are KEPT for reruns.
param(
    [string]$SF = '0.001',
    [string]$Reltalk = '',
    [switch]$SkipProbe
)
$ErrorActionPreference = 'Stop'
$env:GIT_PAGER = 'cat'
$env:DOTTALK_INDEX_TRACE = '0'
Set-Location D:\code\ccode
$py     = 'D:\code\ccode\.venv312\Scripts\python.exe'
$duck   = 'C:\Users\deral\AppData\Local\duckdb\cli\2.0.1\duckdb.exe'
$exe    = 'D:\code\ccode\dottalkpp\cmp_tag_engine\dottalkpp.exe'
$data   = 'D:\code\ccode\dottalkpp\data'
$bundle = Join-Path $data 'systems\tpch_derived'
if (-not $Reltalk) { $Reltalk = Join-Path $bundle 'reltalk' }
$tag    = 'sf' + $SF.Replace('.', '_')
$sfdir  = Join-Path $bundle $tag
foreach ($p in $py, $duck, $exe, "$bundle\scripts\tpch_bundle.py", "$Reltalk\scripts\run_reltalk.py", "$Reltalk\scripts\probe_sf1_hops.dts") {
    if (-not (Test-Path $p)) { throw "missing: $p" }
}
function Step([string]$name, [scriptblock]$body) {
    $t = [Diagnostics.Stopwatch]::StartNew(); & $body; $t.Stop()
    Write-Host ("TIMING {0}: {1:N1} s" -f $name, $t.Elapsed.TotalSeconds)
}
Write-Host "engine: $exe"
Write-Host ("engine SHA256: " + (Get-FileHash $exe -Algorithm SHA256).Hash)

# 1. Data for SF<x>: generate + build once; later runs reuse it.
if (-not (Test-Path "$sfdir\duckdb\tpch.duckdb")) {
    Step "generate SF $SF (DuckDB dbgen + feeds)" {
        & $py -I "$bundle\scripts\tpch_bundle.py" gen --sf $SF --duckdb $duck
        if ($LASTEXITCODE -ne 0) { throw 'generate failed' }
    }
}
if (-not (Test-Path "$sfdir\dbf\lineitem.dbf")) {
    foreach ($d in 'proofs', 'dbf', 'indexes', 'lmdb') { New-Item -ItemType Directory -Force (Join-Path $sfdir $d) | Out-Null }
    $log = "$sfdir\proofs\build_transcript.txt"
    Step "engine build SF $SF (tag exe)" {
        Push-Location $data
        try { & $exe --script "$sfdir\scripts\build.dts" *> $log } finally { Pop-Location }
    }
    $contract = Get-Content -Raw "$sfdir\tpch_contract.json" | ConvertFrom-Json
    $text = Get-Content -Raw $log
    $imported = [regex]::Matches($text, 'Rows imported: (\d+)') | ForEach-Object { [int]$_.Groups[1].Value }
    $want = $contract.tables.PSObject.Properties | ForEach-Object { [int]$_.Value.rows }
    if (($imported -join ',') -ne ($want -join ',')) { throw "row counts differ: imported $($imported -join ',') vs contract $($want -join ','); read $log" }
    Write-Host ("BUILD OK: {0:N0} rows" -f ($imported | Measure-Object -Sum).Sum)
}

# 2. The 22 RelTalk ports + variants, graded vs DuckDB. Exit 1 = at least one FAIL (Q09 is expected
#    to FAIL at SF0.001: duplicate partsupp keys in DuckDB's tiny data; see the report).
Step "RelTalk ports SF $SF" {
    & $py -I "$Reltalk\scripts\run_reltalk.py" --sf $SF --bundle $bundle --engine $exe --duckdb $duck --variants
    Write-Host "run_reltalk exit $LASTEXITCODE"
}
Write-Host "Report: $sfdir\reltalk_proofs\reltalk_report.txt"

# 3. SF1 hop probe (read-only on the SF1 tables).
if (-not $SkipProbe) {
    if (-not (Test-Path "$bundle\sf1\dbf\lineitem.dbf")) { throw "no SF1 tables at $bundle\sf1" }
    $plog = "$Reltalk\probe_sf1_transcript.txt"
    Step 'SF1 hop probe' {
        Push-Location $data
        try { & $exe --script "$Reltalk\scripts\probe_sf1_hops.dts" *> $plog } finally { Pop-Location }
    }
    $marks = @{}
    foreach ($m in [regex]::Matches((Get-Content -Raw $plog), 'T@(\S+?)_(a|b)\s+([0-9.]+)')) {
        $marks["$($m.Groups[1].Value)|$($m.Groups[2].Value)"] = [double]$m.Groups[3].Value
    }
    $rows = foreach ($k in ($marks.Keys | Where-Object { $_ -like '*|a' } | Sort-Object)) {
        $n = $k.Split('|')[0]
        if ($marks.ContainsKey("$n|b")) { [pscustomobject]@{ probe = $n; seconds = [math]::Round($marks["$n|b"] - $marks[$k], 3) } }
    }
    $rows | Format-Table -AutoSize | Out-String | Write-Host
    $rows | Export-Csv -NoTypeInformation "$Reltalk\probe_sf1_times.csv"
    Write-Host "Probe transcript: $plog"
}
