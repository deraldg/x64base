# @dottalk.file v1
# subsystem: bindings
# layer: test
# owns: test of the ODBC inspection run cleanup, on a throwaway folder and repository
# project: project.x64base.odbc
# lane: AIF-177
# owner: member.derald
# status: experimental
# entry: pwsh -NoProfile -File tools/odbc_inspect/Test-InspectionRunCleanup.ps1
# invoked_by: tools/odbc_inspect/CMakeLists.txt (ctest odbc_inspection_cleanup)
# Exit code 0 = every check passed. Uses its own temp folder and removes it.
$ErrorActionPreference = 'Stop'
$tool = Join-Path $PSScriptRoot 'Remove-OldInspectionRuns.ps1'
$t = Join-Path ([IO.Path]::GetTempPath()) "x64odbc-cleanup-$([guid]::NewGuid().ToString('N'))"
$script:bad = 0
function Check([string]$what, [bool]$ok) { Write-Host "$(if ($ok) { 'PASS' } else { 'FAIL' }) $what"; if (-not $ok) { $script:bad++ } }
function New-Run([string]$name, [bool]$marked = $true) {
  $d = Join-Path $work $name
  New-Item -ItemType Directory -Force (Join-Path $d 'data-write/t.cdx.d') | Out-Null
  Set-Content (Join-Path $d 'data-write/t.cdx.d/data.mdb') 'x'
  (Get-Item (Join-Path $d 'data-write/t.cdx.d/data.mdb')).IsReadOnly = $true
  if ($marked) { Set-Content (Join-Path $d 'auto-cleanup.txt') 'x' }
}
function Left { (@(Get-ChildItem $work -Directory | Sort-Object Name | ForEach-Object Name) -join ' ') }
try {
  $work = Join-Path $t 'inspection-work'; $repo = Join-Path $t 'repo'
  New-Item -ItemType Directory -Force $work, (Join-Path $repo 'docs/manuals'), (Join-Path $repo 'tools/odbc_inspect/reports'), (Join-Path $repo 'labtalk/proofs/runs') | Out-Null
  & git -C $repo init -q
  Set-Content (Join-Path $repo 'docs/manuals/a.md') 'work dir D:\x\inspection-work\run-20260102-000000\data'
  Set-Content (Join-Path $repo 'tools/odbc_inspect/reports/kept.json') '"inspection-work\\run-20260102-010000\\data"'
  Set-Content (Join-Path $repo 'labtalk/proofs/runs/inspection.txt') 'work dir D:\x\run-20260102-020000'
  & git -C $repo -c core.autocrlf=false add tools labtalk
  Set-Content (Join-Path $repo 'tools/odbc_inspect/reports/new.md') 'run-20260103-000000'   # not tracked: every run writes one
  New-Run 'run-20260101-000000' $false     # made before the marker existed
  New-Run 'run-20260102-000000'            # cited by a manual
  New-Run 'run-20260102-010000'            # cited by a tracked report
  New-Run 'run-20260102-020000'            # cited by a tracked proof
  New-Run 'run-20260103-000000'            # named only by an untracked report
  New-Run 'run-20260104-000000'
  New-Run 'run-20260105-000000'
  New-Run 'run-20260106-000000'
  New-Run 'notes'                          # not a run name

  $o = @(& $tool -WorkDir $work -Root (Join-Path $t 'missing') -Keep 2)
  Check 'git cannot answer: nothing removed, one warning' (@(Get-ChildItem $work).Count -eq 9 -and $o.Count -eq 1 -and $o[0] -like 'WARN*')

  $o = @(& $tool -WorkDir $work -Root $repo -Keep 2)
  Check 'keeps newest two, cited, unmarked and other folders' ((Left) -eq 'notes run-20260101-000000 run-20260102-000000 run-20260102-010000 run-20260102-020000 run-20260105-000000 run-20260106-000000')
  Check 'names the two it removed' (($o -join '|') -eq 'removed old run run-20260104-000000|removed old run run-20260103-000000')
  Check 'second pass has nothing to do' (@(& $tool -WorkDir $work -Root $repo -Keep 2).Count -eq 0)

  Set-Content (Join-Path $repo 'docs/manuals/a.md') 'nothing cited'
  $null = & $tool -WorkDir $work -Root $repo -Keep 2
  Check 'a run no manual cites any more goes' (-not (Test-Path (Join-Path $work 'run-20260102-000000')))
} finally {
  if (Test-Path $t) { Remove-Item -LiteralPath $t -Recurse -Force }
}
exit $(if ($script:bad) { 1 } else { 0 })
