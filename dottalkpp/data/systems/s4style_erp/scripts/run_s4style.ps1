param([double]$SF = 0.01, [int]$Seed = 3250, [switch]$SkipBuild)
$ErrorActionPreference = 'Stop'
$root = Resolve-Path (Join-Path $PSScriptRoot '..\..\..\..\..')
Set-Location $root
$py = Join-Path $root '.venv312\Scripts\python.exe'
$tag = 'sf' + ($SF.ToString([Globalization.CultureInfo]::InvariantCulture) -replace '\.', '_')
$rel = "systems/s4style_erp/$tag"
$sfdir = Join-Path $root "dottalkpp\data\systems\s4style_erp\$tag"
$scripts = $PSScriptRoot
function Step([string]$name, [scriptblock]$body) {
    $t = [Diagnostics.Stopwatch]::StartNew()
    & $body
    if ($LASTEXITCODE -ne 0) { throw "STOP: $name failed ($LASTEXITCODE)" }
    Write-Host ("TIMING {0}: {1:N1} s" -f $name, $t.Elapsed.TotalSeconds)
}
Step 'generate' { & $py -I (Join-Path $scripts 'generate_s4style.py') --sf $SF --seed $Seed --out $sfdir }
Step 'sqlite checks' { & $py -I (Join-Path $scripts 's4style_checks.py') (Join-Path $sfdir 'sqlite\s4style_erp.sqlite') }
Step 'feeds' { & $py -I (Join-Path $scripts 's4style_feeds.py') --root $sfdir --rel $rel }
if ($SkipBuild) { return }
New-Item -ItemType Directory -Force (Join-Path $sfdir 'proofs') | Out-Null
$log = Join-Path $sfdir 'proofs\build_transcript.txt'
Step 'engine build' {
    pwsh -NoProfile -File (Join-Path $root 'datarun.ps1') -CommandLines "DOTSCRIPT $rel/scripts/build.dts" *> $log
}
$bad = Select-String -Path $log -Pattern 'refus|error|fail' -SimpleMatch:$false | Select-Object -First 20
if ($bad) { Write-Host 'Build transcript lines to read:'; $bad | ForEach-Object { $_.Line } }
Step 'oracle' { & $py -I (Join-Path $scripts 's4style_oracle.py') --sf $tag }
