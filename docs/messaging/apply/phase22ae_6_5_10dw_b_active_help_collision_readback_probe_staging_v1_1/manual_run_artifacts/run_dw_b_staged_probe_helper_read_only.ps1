param(
  [Parameter(Mandatory=$true)][string]$RepoRoot,
  [Parameter(Mandatory=$true)][string]$PythonExe,
  [Parameter(Mandatory=$true)][string]$DwBReportDir,
  [switch]$WriteTranscript
)

$ErrorActionPreference = "Stop"
Write-Host "DW-B staged probe helper: read-only placeholder."
Write-Host "RepoRoot: $RepoRoot"
Write-Host "ReportDir: $DwBReportDir"
Write-Host "Inspect proposed keys CSV before any runtime readback."
Write-Host "No HELP DATA apply, no CMDHELPCHK apply, no source mutation."
if ($WriteTranscript) {
  $Transcript = Join-Path $DwBReportDir "MESSAGE_LOCALE_PHASE22AE_6_5_10DX_B_ACTIVE_HELP_COLLISION_READBACK_PROBE_OPERATOR_TRANSCRIPT_PLACEHOLDER.txt"
  "DW-B staged probe helper executed read-only at $(Get-Date -Format o)" | Set-Content -LiteralPath $Transcript -Encoding UTF8
  "No active HELP apply executed by this helper." | Add-Content -LiteralPath $Transcript -Encoding UTF8
  Write-Host "Transcript placeholder written: $Transcript"
}
