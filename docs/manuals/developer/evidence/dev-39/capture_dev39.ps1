# Captures dev-39 evidence. Each file starts with the exact command(s).
param([string]$Out = 'docs/manuals/developer/evidence/dev-39', [string]$Suffix = '')
$ErrorActionPreference = 'Continue'
Set-Location (git rev-parse --show-toplevel)
$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
New-Item -ItemType Directory -Force -Path $Out | Out-Null

function Redact([string]$s) {
    $s = $s -replace [regex]::Escape($env:USERPROFILE), '<USERPROFILE>'
    $s = $s -replace [regex]::Escape(($env:USERPROFILE -replace '\\','/')), '<USERPROFILE>'
    return $s
}
function Cap([string]$name, [string[]]$cmds) {
    $lines = New-Object System.Collections.Generic.List[string]
    $lines.Add("# captured $(Get-Date -Format s) on Windows host, PowerShell $($PSVersionTable.PSVersion), HEAD $(git rev-parse --short=9 HEAD)")
    foreach ($c in $cmds) {
        $lines.Add("PS> $c")
        $o = & ([scriptblock]::Create($c)) *>&1 | ForEach-Object { "$_" }
        $code = $LASTEXITCODE
        foreach ($l in $o) { $lines.Add($l) }
        $lines.Add("[exit $code]")
        $lines.Add('')
    }
    $text = Redact ($lines -join "`n")
    Set-Content -LiteralPath (Join-Path $Out "$name$Suffix.console.txt") -Value $text -Encoding utf8NoBOM
}

Cap 'tags_and_releases' @(
  'git --no-pager tag -l "v*"',
  'git ls-remote --tags origin "v1*"',
  'gh release list --repo deraldg/x64base --limit 15'
)
Cap 'release_v130_assets' @(
  'gh release view v1.3.0-beta --repo deraldg/x64base --json tagName,isDraft,isPrerelease,publishedAt,targetCommitish,assets --jq "{tag:.tagName,draft:.isDraft,prerelease:.isPrerelease,published:.publishedAt,target:.targetCommitish,assets:[.assets[]|{name,size,digest}]}"',
  'Select-String -Path docs/manuals/user/install.md -Pattern "3194bb341c9185e5c2248a911330327db59aa4fe41446daa200fd122da7c4c8d" | ForEach-Object { "install.md:{0}: {1}" -f $_.LineNumber, $_.Line.Trim() }'
)
Cap 'staging_head' @(
  'git -C C:\x64base rev-parse HEAD',
  'git -C C:\x64base tag -l "v1*"',
  'git -C C:\x64base --no-pager log -1 --format="%h %cs %s"',
  'git ls-remote origin "refs/tags/v1.3.0-beta^{}"'
)
Cap 'audit_drift_reportonly' @(
  'pwsh -NoProfile -File tools/staging/audit-drift.ps1 -ReportOnly'
)
Cap 'closure_check_3b' @(
  '$miss = git grep -h -o -E ''"[A-Za-z0-9_\\/.-]+\.dts"'' -- src/cli/cmd_regression.cpp | ForEach-Object { $_.Trim(''"'') -replace ''\\'',''/'' } | Sort-Object -Unique | ForEach-Object { $p = "dottalkpp/data/scripts/$_"; if (-not (Test-Path "C:\x64base\$p")) { "MISSING on main: $p" } }; $miss; "registered .dts checked: " + (git grep -h -o -E ''"[A-Za-z0-9_\\/.-]+\.dts"'' -- src/cli/cmd_regression.cpp | Sort-Object -Unique).Count + "; missing: " + @($miss).Count'
)
Cap 'generate_public_manifest_check' @(
  '& $py12 tools/staging/generate_public_manifest.py --check'
)
Cap 'check_version_coherence' @(
  '& $py12 tools/staging/check_version_coherence.py'
)
Cap 'cmake_presets' @(
  'cmake --list-presets',
  'cmake --list-presets=build',
  'ctest --preset pro-md-Release -N -R package_manifest'
)
Cap 'build_matrix_drift' @(
  'pwsh -NoProfile -File docs/manuals/developer/evidence/dev-39/build_matrix_drift.ps1'
)
$invCmds = foreach ($p in 'development','lean','educational','professional') {
  "& `$py12 tools/packaging/build_product_inventory.py --root . --manifest config/package/$p.manifest --product $($p.ToUpper()) --output $Out/package_inventory_$p$Suffix.json"
}
Cap 'package_inventory' $invCmds
