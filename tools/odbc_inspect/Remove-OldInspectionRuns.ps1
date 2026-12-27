# @dottalk.file v1
# subsystem: bindings
# layer: helper
# owns: retention of the ODBC inspection run folders (newest runs plus the cited runs)
# project: project.x64base.odbc
# lane: AIF-177
# owner: member.derald
# status: experimental
# invoked_by: tools/odbc_inspect/Invoke-OdbcInspection.ps1
<#
.SYNOPSIS
  Removes old run-<stamp> folders that the ODBC inspection harness made.
.DESCRIPTION
  An lmdb run leaves about 1 GB, and nothing removed it: 82 runs filled drive D:
  on Grimwood (2026-12-26 PT). Owner ruling the same day: keep the newest two
  runs and every run the manual cites.

  A run folder is removed only when ALL of these hold:
    - its name is run-<yyyyMMdd>-<HHmmss>;
    - it carries the marker file the harness writes into each new run
      (auto-cleanup.txt). Older runs have none, so they are never touched, and
      deleting the marker keeps a run for good;
    - it is not one of the newest -Keep runs;
    - no file under docs/manuals names it, and no COMMITTED file under
      tools/odbc_inspect/reports or labtalk/proofs does. Every plain run writes
      an uncommitted report that names itself, so those must not count. If git
      cannot answer, nothing is removed;
    - it is not itself a link or junction.

  The rule follows Remove-OldRuns in tools/backup_tools/grimwood_backup.ps1:
  sort by the stamp in the name, and one stuck folder is a warning, not a failure.
  Writes one line per removed or stuck folder to the output. Never throws.
#>
param(
  [Parameter(Mandatory)][string]$WorkDir,
  [Parameter(Mandatory)][string]$Root,
  [ValidateRange(1, 1000)][int]$Keep = 2
)
$ErrorActionPreference = 'Stop'
$marker = 'auto-cleanup.txt'
try {
  $runs = @(Get-ChildItem -LiteralPath $WorkDir -Directory |
    Where-Object { $_.Name -match '^run-\d{8}-\d{6}$' } | Sort-Object Name -Descending)
  $old = @($runs | Select-Object -Skip $Keep | Where-Object {
    -not ($_.Attributes -band [IO.FileAttributes]::ReparsePoint) -and (Test-Path -LiteralPath (Join-Path $_.FullName $marker)) })
  if (-not $old.Count) { return }

  # Asked fresh each time, so a run cited tomorrow is safe tomorrow. git grep
  # exits 0 with matches, 1 with none, and anything else means it failed.
  $pattern = 'run-[0-9]{8}-[0-9]{6}'
  $cited = @(& git -C $Root grep --untracked -I -h -o -E $pattern -- docs/manuals 2>&1 | ForEach-Object { "$_" })
  if ($LASTEXITCODE -gt 1) { "WARN: old runs kept, git could not search the manuals: $cited"; return }
  $cited += @(& git -C $Root grep -I -h -o -E $pattern -- tools/odbc_inspect/reports labtalk/proofs 2>&1 | ForEach-Object { "$_" })
  if ($LASTEXITCODE -gt 1) { "WARN: old runs kept, git could not search the committed reports: $cited"; return }
} catch { "WARN: old runs kept: $($_.Exception.Message)"; return }

foreach ($r in $old) {
  if ($cited -contains $r.Name) { continue }
  try {
    # The marker goes last: a folder that is only half removed is tried again next run.
    Get-ChildItem -LiteralPath $r.FullName -Force | Where-Object Name -ne $marker | Remove-Item -Recurse -Force
    Remove-Item -LiteralPath $r.FullName -Recurse -Force
    "removed old run $($r.Name)"
  } catch { "WARN: old run $($r.Name) not fully removed: $($_.Exception.Message)" }
}
