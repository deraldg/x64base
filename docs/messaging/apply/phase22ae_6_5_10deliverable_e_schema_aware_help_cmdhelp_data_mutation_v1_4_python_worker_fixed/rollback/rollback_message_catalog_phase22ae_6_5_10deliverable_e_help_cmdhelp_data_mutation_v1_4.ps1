param([Parameter(Mandatory=$true)][string]$RepoRoot)
$ErrorActionPreference = "Stop"
$repo = (Resolve-Path -LiteralPath $RepoRoot).Path
$backupRoot = Join-Path $repo "docs\messaging\apply\phase22ae_6_5_10deliverable_e_schema_aware_help_cmdhelp_data_mutation_v1_4_python_worker_fixed\backup"
$helpRoot = Join-Path $repo "dottalkpp\data\HELP"
Copy-Item -LiteralPath (Join-Path $backupRoot "help_topic.dbf") -Destination (Join-Path $helpRoot "help_topic.dbf") -Force
$dbt = Join-Path $backupRoot "help_topic.dbt"; if (Test-Path -LiteralPath $dbt) { Copy-Item -LiteralPath $dbt -Destination (Join-Path $helpRoot "help_topic.dbt") -Force }
Copy-Item -LiteralPath (Join-Path $backupRoot "help_artifacts.dbf") -Destination (Join-Path $helpRoot "help_artifacts.dbf") -Force
$dbt = Join-Path $backupRoot "help_artifacts.dbt"; if (Test-Path -LiteralPath $dbt) { Copy-Item -LiteralPath $dbt -Destination (Join-Path $helpRoot "help_artifacts.dbt") -Force }
Copy-Item -LiteralPath (Join-Path $backupRoot "help_section.dbf") -Destination (Join-Path $helpRoot "help_section.dbf") -Force
$dbt = Join-Path $backupRoot "help_section.dbt"; if (Test-Path -LiteralPath $dbt) { Copy-Item -LiteralPath $dbt -Destination (Join-Path $helpRoot "help_section.dbt") -Force }
Copy-Item -LiteralPath (Join-Path $backupRoot "help_line.dbf") -Destination (Join-Path $helpRoot "help_line.dbf") -Force
$dbt = Join-Path $backupRoot "help_line.dbt"; if (Test-Path -LiteralPath $dbt) { Copy-Item -LiteralPath $dbt -Destination (Join-Path $helpRoot "help_line.dbt") -Force }
Copy-Item -LiteralPath (Join-Path $backupRoot "commands.dbf") -Destination (Join-Path $helpRoot "commands.dbf") -Force
$dbt = Join-Path $backupRoot "commands.dbt"; if (Test-Path -LiteralPath $dbt) { Copy-Item -LiteralPath $dbt -Destination (Join-Path $helpRoot "commands.dbt") -Force }
Copy-Item -LiteralPath (Join-Path $backupRoot "cmd_args.dbf") -Destination (Join-Path $helpRoot "cmd_args.dbf") -Force
$dbt = Join-Path $backupRoot "cmd_args.dbt"; if (Test-Path -LiteralPath $dbt) { Copy-Item -LiteralPath $dbt -Destination (Join-Path $helpRoot "cmd_args.dbt") -Force }
Write-Host "Deliverable-E v1.4 rollback restored active HELP DBF/DBT backups."
