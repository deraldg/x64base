# @dottalk.file v1
# subsystem: sqld
# layer: launcher
# owns: the public page's bundle as a GitHub release, so the site can be set up again from there
# project: project.x64base.gui
# lane: AIF-215
# owner: member.derald
# status: experimental
# entry: pwsh -NoProfile -File Release-PublicPage.ps1 -Bundle <x64base-public-page-*.tar.gz> [-Draft] [-Tag site-2026.12.29]
# invoked_by: manual
#
# Without -Draft it only looks and says what it would do. With -Draft it makes a draft
# release, which only the repository's owner sees. Publishing is the button on that page:
# this script never does it. Uses the gh program, signed in.
# The nightly backup keeps every release's files too (tools/backup_tools/github_export.py).
# The tag must not start with v: that starts the beta's build (.github/workflows/release.yml).
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Bundle,
    [string]$Tag = "site-$(Get-Date -Format 'yyyy.MM.dd')",
    [string]$Repo = 'deraldg/x64base',
    [switch]$Draft
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false   # exit codes are looked at below
if ($Tag -notmatch '^site-\d{4}\.\d\d\.\d\d(-\d+)?$') { throw "The tag must look like site-2026.12.29 or site-2026.12.29-2, not $Tag" }
if (-not (Test-Path -LiteralPath $Bundle -PathType Leaf)) { throw "There is no bundle at $Bundle" }
$Bundle = (Resolve-Path -LiteralPath $Bundle).Path
$top = 'x64base-public-page'

# What is inside. Nobody can take back what was public once, so a login stops it here.
$inside = @(& tar -tzf $Bundle)
if ($LASTEXITCODE -ne 0) { throw 'The bundle cannot be read.' }
foreach ($need in 'COMMIT', 'LICENSE', 'THIRD_PARTY_LICENSES.txt', 'setup.sh') {
    if ($inside -notcontains "$top/$need") { throw "The bundle has no $need. Make it again with today's bundle.sh." }
}
$private = @($inside | Where-Object { $_ -notmatch '/node_modules/' -and $_ -match '(?i)(^|/)(SYS(USER|CRED|TOKEN|SESSION|MEMBER)[^/]*|metadata|identity|[^/]*token|[^/]*\.(token|key|pem|pfx|env))(/|$)' })
if ($private) { throw "These may hold a login, so nothing was sent: $($private -join ', ')" }

$work = Join-Path ([IO.Path]::GetTempPath()) "x64base-release-$PID"
New-Item -ItemType Directory -Path $work | Out-Null
try {
    & tar -xzf $Bundle -C $work "$top/COMMIT"
    if ($LASTEXITCODE -ne 0) { throw 'The bundle cannot be read.' }
    $commit = (Get-Content -LiteralPath (Join-Path $work $top 'COMMIT') -Raw).Trim()
    if ($commit -notmatch '^[0-9a-f]{40}$') { throw "COMMIT in the bundle is not a commit: $commit" }

    # The source of what is given away must be there for everybody, and stay there.
    $where = & gh api "repos/$Repo/compare/$commit...development" --jq .status
    if ($LASTEXITCODE -ne 0) { throw "GitHub did not answer about commit $commit. Is gh signed in?" }
    if ($where -notin 'ahead', 'identical') { throw "Commit $($commit.Substring(0, 9)) is not in development yet. Merge its pull request first." }
    $tags = @(& gh api "repos/$Repo/releases?per_page=100" --jq '.[].tag_name')
    if ($LASTEXITCODE -ne 0) { throw 'GitHub did not list the releases.' }
    if ($tags -contains $Tag) { throw "There is a release $Tag already. Name another with -Tag, such as $Tag-2." }

    $name = Split-Path $Bundle -Leaf
    $sum = (Get-FileHash -LiteralPath $Bundle -Algorithm SHA256).Hash.ToLower()
    $sumFile = Join-Path $work "$name.sha256"
    [IO.File]::WriteAllText($sumFile, "$sum  $name`n")
    $notes = Join-Path $work 'notes.md'
    [IO.File]::WriteAllText($notes, @"
The package that runs https://try.x64base.ai : the SQL server, the web page and its sample databases.

To set the site up on a new computer with Ubuntu 24.04 that does nothing else:

    sha256sum -c $name.sha256
    tar xzf $name
    cd $top
    sudo ./setup.sh your.name.example

README.md in the package says the rest. It holds no login: setup.sh makes a new one there.

Built from commit $commit. x64base is under the GPL, version 3 (LICENSE); the outside
programs in the package are listed with their licenses in THIRD_PARTY_LICENSES.txt.
The Chinook sample data is by Luis Rocha, MIT. All the companies and people are made up.
Not affiliated with or endorsed by SAP SE.
"@)
    $files = @($Bundle, $sumFile, (Join-Path $PSScriptRoot 'Update-PublicPage.ps1'))
    Write-Host "Release: $Tag, a pre-release in $Repo"
    Write-Host "Commit:  $commit, in development"
    $files | ForEach-Object { Write-Host ('File:    {0}, {1:N1} MB' -f (Split-Path $_ -Leaf), ((Get-Item -LiteralPath $_).Length / 1MB)) }
    Write-Host "SHA256:  $sum"
    if (-not $Draft) { Write-Host 'Nothing was sent. Run it again with -Draft to make the draft.'; exit 0 }
    & gh release create $Tag @files --repo $Repo --target $commit --title "The site try.x64base.ai, $($Tag.Substring(5))" --notes-file $notes --draft --prerelease --latest=false
    if ($LASTEXITCODE -ne 0) { throw 'GitHub did not make the draft. Look at the releases page before you run it again.' }
    Write-Host "DONE. Only you see the draft: https://github.com/$Repo/releases"
} finally { Remove-Item -LiteralPath $work -Recurse -Force }
