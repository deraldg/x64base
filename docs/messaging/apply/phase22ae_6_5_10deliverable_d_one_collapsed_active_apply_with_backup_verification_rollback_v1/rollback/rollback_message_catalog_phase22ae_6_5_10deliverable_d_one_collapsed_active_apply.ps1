param(
  [Parameter(Mandatory=$true)][string]$RepoRoot
)
$ErrorActionPreference = "Stop"
$repo = (Resolve-Path -LiteralPath $RepoRoot).Path
$ledger = Join-Path $repo "docs\messaging\active\phase22ae_6_5_10deliverable_d_one_collapsed_active_apply_v1\MESSAGE_LOCALE_PHASE22AE_6_5_10DELIVERABLE_D_ACTIVE_APPLY_LEDGER.json"
$journal = Join-Path $repo "docs\messaging\MESSAGE_CATALOG_ACTIVE_APPLY_JOURNAL.md"
$backupRoot = Join-Path $repo "docs\messaging\apply\phase22ae_6_5_10deliverable_d_one_collapsed_active_apply_with_backup_verification_rollback_v1\backup"
$ledgerBackup = Join-Path $backupRoot "PRE_DELIVERABLE_D_ACTIVE_APPLY_LEDGER.json"
$journalBackup = Join-Path $backupRoot "PRE_DELIVERABLE_D_MESSAGE_CATALOG_ACTIVE_APPLY_JOURNAL.md"
if (Test-Path -LiteralPath $ledgerBackup) { Copy-Item -LiteralPath $ledgerBackup -Destination $ledger -Force } elseif (Test-Path -LiteralPath $ledger) { Remove-Item -LiteralPath $ledger -Force }
if (Test-Path -LiteralPath $journalBackup) { Copy-Item -LiteralPath $journalBackup -Destination $journal -Force }
Write-Host "Deliverable-D rollback completed for active apply ledger/journal."
