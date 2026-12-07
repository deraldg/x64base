# build_matrix_drift.ps1 -- dev-39 evidence. READ-ONLY.
# Compares the hand-seeded build-matrix registries (SYSBUILDOPT / SYSBUILDMX import
# CSVs) against the tree they describe: every CMake option() name, and every visible
# configure preset. Writes nothing; prints the differences.
# Run from the clone root:  pwsh -NoProfile -File docs/manuals/developer/evidence/dev-39/build_matrix_drift.ps1
$ErrorActionPreference = 'Stop'
Set-Location (git rev-parse --show-toplevel)

$optCsv = 'dottalkpp/data/scripts/metadata/SYSBUILDOPT_IMPORT_v1.csv'
$mxCsv  = 'dottalkpp/data/scripts/metadata/SYSBUILDMX_IMPORT_v1.csv'

# CMake option() declarations in tracked CMake files.
$decl = git grep -n -E '^\s*option\(\s*[A-Z_0-9]+' -- '*CMakeLists.txt' '*.cmake'
$opts = $decl | ForEach-Object {
    if ($_ -match '^([^:]+):(\d+):\s*option\(\s*([A-Z_0-9]+)') {
        [pscustomobject]@{ Name = $Matches[3]; Where = "$($Matches[1]):$($Matches[2])" }
    }
}
$optNames = $opts.Name | Sort-Object -Unique

$opt = Import-Csv $optCsv
$mx  = Import-Csv $mxCsv
$csvOpt = $opt | Where-Object KIND -eq 'option' | ForEach-Object { $_.OPT_ID.Trim() }

"SYSBUILDOPT rows: $($opt.Count)  (by KIND: " + (($opt | Group-Object KIND | Sort-Object Name | ForEach-Object { "$($_.Name)=$($_.Count)" }) -join ', ') + ')'
"SYSBUILDMX rows:  $($mx.Count)  (by STATE: " + (($mx | Group-Object STATE | Sort-Object Name | ForEach-Object { "$($_.Name)=$($_.Count)" }) -join ', ') + ')'
"CMake option() names in tree: $($optNames.Count); SYSBUILDOPT KIND=option rows: $($csvOpt.Count)"
''
'option() in tree, no SYSBUILDOPT row:'
$opts | Where-Object { $_.Name -notin $csvOpt } | Sort-Object Name -Unique | ForEach-Object { "  $($_.Name)  ($($_.Where))" }
'SYSBUILDOPT option row, no option() in tree:'
$csvOpt | Where-Object { $_ -notin $optNames } | ForEach-Object { "  $_" }
''
$presets = (Get-Content CMakePresets.json -Raw | ConvertFrom-Json).configurePresets | Where-Object { -not $_.hidden } | ForEach-Object name
$mxPresets = $mx | ForEach-Object { $_.PRESET.Trim() }
"Visible configure presets: $($presets.Count)"
'Preset with no SYSBUILDMX row whose PRESET is exactly that name:'
$presets | Where-Object { $_ -notin $mxPresets } | ForEach-Object {
    $p = $_
    $near = ($mx | Where-Object { $_.PRESET -match [regex]::Escape($p) } | ForEach-Object { "$($_.MX_ID)='$($_.PRESET.Trim())'" }) -join '; '
    "  $p" + $(if ($near) { "   nearest: $near" } else { '' })
}
''
'Release-tier rows (TIER=release):'
$mx | Where-Object TIER -eq 'release' | ForEach-Object { "  $($_.MX_ID) | $($_.PRESET.Trim()) | $($_.RUNS_ON.Trim()) | STATE=$($_.STATE.Trim())" }
