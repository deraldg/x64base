# Windows check for the scratch-copy helper (tools/checks/scratch_data.py) and the gate
# check that refuses new script lines that make a link (check_scratch_links.py).
# Runs both unit test files (they make and remove real junctions in folders of their own),
# then makes one empty scratch folder beside this clone and removes it again.
# Live data is not read, copied or changed.
# Fallback: revert the PR. It changes no engine code and no file format.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-SCRATCHCOPY-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$transcript = Join-Path (Get-Location) "dottalkpp\data\tmp\scratchcopy_check_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}
try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1
    if (-not (Test-Path 'tools\checks\scratch_data.py')) {
        throw 'The scratch-copy helper is not merged into development yet. Merge the PR on GitHub, then run this script again.'
    }
    $PSNativeCommandUseErrorActionPreference = $false
    $py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
    foreach ($t in 'tools\checks\test_scratch_data.py', 'tools\staging\test_check_scratch_links.py') {
        & $py12 $t
        $verdicts["Unit tests: $(Split-Path $t -Leaf)"] = if ($LASTEXITCODE -eq 0) { 'PASS' } else { "FAIL (exit $LASTEXITCODE)" }
    }
    $made = @(& $py12 tools\checks\scratch_data.py make --name merge-check | ForEach-Object { "$_" })
    $data = $made[-1]
    $ok = $LASTEXITCODE -eq 0 -and (Test-Path -LiteralPath $data) -and $data -notlike "$env:TEMP*"
    $verdicts['Makes a folder outside TEMP'] = if ($ok) { "PASS ($data)" } else { "FAIL ($data)" }
    if ($ok) {
        & $py12 tools\checks\scratch_data.py remove $data
        $gone = $LASTEXITCODE -eq 0 -and -not (Test-Path -LiteralPath $data)
        $verdicts['Removes it again'] = if ($gone) { 'PASS' } else { "FAIL ($data)" }
    }
}
catch { $verdicts['Script stopped'] = "FAIL ($($_.Exception.Message))" }
finally {
    Write-Host ''
    Write-Host '==== Scratch copy check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-46} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Stop-Transcript | Out-Null
}
