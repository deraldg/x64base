# User manual proof runner for docs/manuals/user/pydottalk.md.
# Runs user_pydottalk_read_v1.py with python -I and only build-pydottalk\python
# on sys.path, against a scratch copy of the COMMITTED x32 STUDENTS.dbf
# (git show HEAD:<path>). The working copy of the table is never opened.
# Writes: a scratch folder under %TEMP% (removed at the end) and the console
# capture beside this script. Needs: .\build_pydottalk.ps1 run first.
#
#   pwsh -NoProfile -File docs\manuals\user\proofs\user_pydottalk_read_v1.ps1
param(
    [string]$Out = 'docs/manuals/user/proofs/user_pydottalk_read_v1.console.txt'
)
$ErrorActionPreference = 'Stop'
$root = git rev-parse --show-toplevel
Set-Location $root
$py12 = Join-Path $root '.venv312\Scripts\python.exe'
$moduleDir = Join-Path $root 'build-pydottalk\python'
$proof = 'docs/manuals/user/proofs/user_pydottalk_read_v1.py'
$rel = 'dottalkpp/data/dbf/x32/STUDENTS.dbf'

function Redact([string]$s) {
    $s = $s -replace [regex]::Escape($env:USERPROFILE), '<USERPROFILE>'
    $s = $s -replace [regex]::Escape(($env:USERPROFILE -replace '\\', '/')), '<USERPROFILE>'
    if ($env:USERNAME) { $s = $s -replace ('(?i)\b' + [regex]::Escape($env:USERNAME) + '\b'), '<USER>' }
    $s = $s -replace '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}', '<EMAIL>'
    return $s
}
function Snap([string]$dir) {
    (Get-ChildItem -LiteralPath $dir -File | Sort-Object Name | ForEach-Object {
        '{0} {1} {2}' -f $_.Name, $_.Length, (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.Substring(0, 16)
    }) -join ' | '
}

$scratch = Join-Path $env:TEMP 'user_pydottalk_read_v1'
Remove-Item -LiteralPath $scratch -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Path $scratch | Out-Null
$table = Join-Path $scratch 'STUDENTS.dbf'
cmd /c "git show HEAD:$rel > `"$table`""
if ($LASTEXITCODE -ne 0) { throw "git show HEAD:$rel failed" }

$lines = New-Object System.Collections.Generic.List[string]
$lines.Add("# captured $(Get-Date -Format s) on Windows host, PowerShell $($PSVersionTable.PSVersion), HEAD $(git rev-parse --short=9 HEAD)")
$lines.Add("# table: scratch copy of HEAD:$rel (blob $(git rev-parse HEAD:$rel))")
$before = Snap $scratch
$lines.Add("# scratch before: $before")
$lines.Add("PS> & `$py12 -I $proof --module-dir build-pydottalk\python <scratch>\STUDENTS.dbf")
$global:LASTEXITCODE = 0
$o = & $py12 -I $proof --module-dir $moduleDir $table 2>&1 | ForEach-Object { "$_" }
$code = $LASTEXITCODE
foreach ($l in $o) { $lines.Add($l) }
$lines.Add("[exit $code]")
$after = Snap $scratch
$lines.Add("# scratch after : $after")
$lines.Add("# scratch unchanged by the run: $($before -eq $after)")
Remove-Item -LiteralPath $scratch -Recurse -Force -ErrorAction SilentlyContinue

$text = Redact ($lines -join "`n")
Set-Content -LiteralPath $Out -Value $text -Encoding utf8NoBOM
Write-Output $text
exit $code
