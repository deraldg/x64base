# @dottalk.file v1
# subsystem: systems
# layer: launcher
# owns: generates, checks and builds the Oregon Rain Forest year, then compares SQLSEL with SQLite
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: pwsh -NoProfile -File dottalkpp\data\systems\oregon_rain_forest\scripts\run_orf.ps1 [-SkipBuild] [-Record]
# invoked_by: manual
param([switch]$SkipBuild, [switch]$Record)
# Oregon Rain Forest LLC: generate the year, check it, build the x64 tables, compare SQLSEL with SQLite.
# Writes only to y2025, which git ignores. -Record also copies the reports to recorded/, for a commit.
$ErrorActionPreference = 'Stop'
$root = Resolve-Path (Join-Path $PSScriptRoot '..\..\..\..\..')
Set-Location $root
$py = Join-Path $root '.venv312\Scripts\python.exe'
$rel = 'systems/oregon_rain_forest/y2025'
$out = Join-Path $root 'dottalkpp\data\systems\oregon_rain_forest\y2025'
function Step([string]$name, [scriptblock]$body) {
    $t = [Diagnostics.Stopwatch]::StartNew()
    & $body
    if ($LASTEXITCODE -ne 0) { throw "STOP: $name failed ($LASTEXITCODE)" }
    Write-Host ("TIMING {0}: {1:N1} s" -f $name, $t.Elapsed.TotalSeconds)
}
Step 'build sheets' { & $py -I (Join-Path $PSScriptRoot 'orf_sheets.py') --check }
Step 'sales catalog' { & $py -I (Join-Path $PSScriptRoot 'orf_catalog.py') --check }
Step 'map to SAP' { & $py -I (Join-Path $PSScriptRoot 'orf_sap_map.py') --check }
Step 'generate' { & $py -I (Join-Path $PSScriptRoot 'generate_orf.py') --out $out }
Step 'sqlite checks' { & $py -I (Join-Path $PSScriptRoot 'orf_checks.py') (Join-Path $out 'sqlite\s4style_erp.sqlite') }
Step 'people and pay' { & $py -I (Join-Path $PSScriptRoot 'orf_payslip.py') check }
Step 'books' { & $py -I (Join-Path $PSScriptRoot 'orf_books.py') --check }
Step 'app' { & $py -I (Join-Path $PSScriptRoot 'orf_app.py') --check }
Step 'drawings' { & $py -I (Join-Path $PSScriptRoot 'orf_diagrams.py') --check }
Step 'feeds' { & $py -I (Join-Path $PSScriptRoot 'orf_feeds.py') --root $out --rel $rel }
if ($Record -and $SkipBuild) { throw 'STOP: -Record needs the whole run, without -SkipBuild' }
if (-not $Record) { Step 'same rows as recorded' { & $py -I (Join-Path $PSScriptRoot 'orf_record.py') } }
if ($SkipBuild) { return }
New-Item -ItemType Directory -Force (Join-Path $out 'proofs') | Out-Null
$log = Join-Path $out 'proofs\build_transcript.txt'
Step 'engine build' {
    pwsh -NoProfile -File (Join-Path $root 'datarun.ps1') -CommandLines "DOTSCRIPT $rel/scripts/build.dts" *> $log
}
$bad = Select-String -Path $log -Pattern 'refus|error|fail' -SimpleMatch:$false | Select-Object -First 20
if ($bad) { Write-Host 'Build transcript lines to read:'; $bad | ForEach-Object { $_.Line } }
Step 'oracle' { & $py -I (Join-Path $PSScriptRoot 'orf_oracle.py') }
Step 'books oracle' { & $py -I (Join-Path $PSScriptRoot 'orf_books_oracle.py') }
Step 'screens' { & $py -I (Join-Path $PSScriptRoot 'orf_screens.py') --check }   # reads the x64base tables just built
if ($Record) { Step 'record' { & $py -I (Join-Path $PSScriptRoot 'orf_record.py') save } }
