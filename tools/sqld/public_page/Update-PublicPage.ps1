# @dottalk.file v1
# subsystem: sqld
# layer: launcher
# owns: puts a new bundle on the public SQL page's server, from the owner's computer, and looks at the page afterwards
# project: project.x64base.gui
# lane: AIF-215
# owner: member.derald
# status: experimental
# entry: pwsh -NoProfile -File Update-PublicPage.ps1 [-Bundle <x64base-public-page-*.tar.gz>] [-Name try.x64base.ai] [-HomeName x64base.ai] [-Key <ssh key>] [-Branch site/x64base.ai] [-Check]
# invoked_by: manual, by whoever holds the server's key
#
# It copies the bundle bundle.sh made to the server and runs the setup.sh inside it. The
# page is away for some seconds. The login stays, and the last programs are kept on the
# server in /opt/x64base.old. -Check only looks at the page and changes nothing.
# When the page passed, the branch site/x64base.ai on GitHub is moved to the bundle's commit,
# so it always shows what is online. That uses the gh program, signed in; without it the
# update is still good, and the script says that the branch stayed.
[CmdletBinding()]
param(
    [string]$Bundle = '',
    [string]$Name = 'try.x64base.ai',
    [string]$HomeName = 'x64base.ai',   # '' for none
    [string]$Key = (Join-Path $HOME '.ssh' 'x64base_server'),
    [string]$Branch = 'site/x64base.ai',   # '' for none; it follows only the page below
    [string]$Repo = 'deraldg/x64base',
    [switch]$Check
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false   # exit codes are looked at below
if ($Name -notmatch '^([a-z0-9]([a-z0-9-]*[a-z0-9])?\.)+[a-z]{2,}$') { throw "-Name must be the page's name, such as try.x64base.ai" }
if ($HomeName -and $HomeName -notmatch '^([a-z0-9]([a-z0-9-]*[a-z0-9])?\.)+[a-z]{2,}$') { throw "-HomeName must be the home page's name, such as x64base.ai" }

# The home page goes on only when its names lead to the page's own server: before that, no
# certificate can be made, and the page would link to somebody else's.
function Get-Address([string]$Of) { try { @([System.Net.Dns]::GetHostAddresses($Of) | ForEach-Object { $_.ToString() } | Sort-Object) -join ' ' } catch { '' } }
$withHome = $false
if ($HomeName) {
    $here = Get-Address $Name
    $away = @($HomeName, "www.$HomeName" | Where-Object { -not $here -or (Get-Address $_) -ne $here })
    $withHome = $away.Count -eq 0
    if (-not $withHome) { Write-Host "No home page this time: $($away -join ' and ') must point at $here first. Everything else goes on." }
}

# What a visitor gets. $true when the page, a query through it and the companies' screens work.
function Test-Page {
    $origin = "https://$Name"
    try {
        $page = Invoke-WebRequest "$origin/" -TimeoutSec 20
        $look = $page.Content -match 'data-stripe=' -and $page.Content -match 'Write a SQL query'
        $body = @{ sql = 'SELECT COUNT(*) FROM CASCADE_Items'; rows = 200 } | ConvertTo-Json -Compress
        $count = Invoke-WebRequest "$origin/sql/run" -Method Post -Body $body -ContentType 'application/json' -Headers @{ Origin = $origin } -TimeoutSec 20
        $asked = $count.Content | ConvertFrom-Json
        Write-Host ("Page: {0}, today's look: {1}. A query: {2}" -f $page.StatusCode, $(if ($look) { 'yes' } else { 'no' }), $(if ($asked.rows) { "$($asked.rows[0][0]) items" } else { $asked.error }))
        $shows = $true
        foreach ($company in 'creamery', 'boats') {   # the moving screens, which Caddy sends itself
            $show = Invoke-WebRequest "$origin/show/$company/screens/" -TimeoutSec 20 -SkipHttpErrorCheck
            $there = $show.StatusCode -eq 200 -and $show.Content -match "href=`"/$company`""
            Write-Host ("The screens of {0}: {1}" -f $company, $(if ($there) { 'yes' } else { "no ($($show.StatusCode))" }))
            $shows = $shows -and $there
        }
        $front = $true
        if ($withHome) {
            $first = Invoke-WebRequest "https://$HomeName/" -TimeoutSec 20 -SkipHttpErrorCheck
            $front = $first.StatusCode -eq 200 -and $first.Content -match "href=`"$origin/sql`""
            Write-Host ("The home page, https://{0}: {1}" -f $HomeName, $(if ($front) { 'yes' } else { "no ($($first.StatusCode))" }))
        }
        return $front -and $look -and $shows -and [bool]$asked.rows
    } catch { Write-Host "The page does not answer yet: $($_.Exception.Message)"; return $false }
}
# The branch is a marker, not a place to work. It may go back (an older bundle), but never
# over a commit that is only there. Says what it did; a branch that stays is no failed update.
function Move-SiteBranch {
    if (-not $Branch -or $Name -ne 'try.x64base.ai') { return }   # somebody else's page has no branch here
    try {
        $commit = "$(& tar -xzOf $Bundle x64base-public-page/COMMIT)".Trim()
        if ($commit -notmatch '^[0-9a-f]{40}$') { throw 'the bundle does not name its commit.' }
        $new = $commit.Substring(0, 9)
        if (-not (Get-Command gh -ErrorAction SilentlyContinue)) { throw 'the gh program is not on this computer.' }
        $heads = @(& gh api "repos/$Repo/git/matching-refs/heads/$Branch" --jq '.[] | .ref + " " + .object.sha' 2>$null)
        if ($LASTEXITCODE -ne 0) { throw 'GitHub did not answer. Is gh signed in?' }
        $old = $heads | Where-Object { $_.StartsWith("refs/heads/$Branch ") } | ForEach-Object { $_.Split(' ')[1] }
        if ($old -eq $commit) { Write-Host "The branch $Branch is at $new already."; return }
        if (-not $old) { & gh api -X POST "repos/$Repo/git/refs" -f "ref=refs/heads/$Branch" -f "sha=$commit" *> $null }
        else {
            $kept = & gh api "repos/$Repo/compare/$old...development" --jq .status 2>$null
            if ($LASTEXITCODE -ne 0) { throw "GitHub could not compare what is there now, $($old.Substring(0, 9)), with development." }
            $force = if ($kept -in 'ahead', 'identical') { 'true' } else { 'false' }   # false: only straight ahead
            & gh api -X PATCH "repos/$Repo/git/refs/heads/$Branch" -f "sha=$commit" -F "force=$force" *> $null
            if ($LASTEXITCODE -ne 0 -and $force -eq 'false') { throw "GitHub refused. It holds $($old.Substring(0, 9)), which is not in development, or $new is not pushed." }
        }
        if ($LASTEXITCODE -ne 0) { throw "GitHub refused. Is commit $new pushed?" }
        Write-Host "The branch $Branch is now at $new, the version online."
    } catch { Write-Host "The page is updated, but the branch $Branch was not moved: $($_.Exception.Message)" }
}
if ($Check) { if (Test-Page) { exit 0 } else { exit 1 } }

if (-not $Bundle) {
    $found = Get-ChildItem -Path (Join-Path $HOME 'Downloads' 'x64base-public-page-*.tar.gz') -File -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (-not $found) { throw 'There is no x64base-public-page-*.tar.gz in Downloads. Download it first, or name it with -Bundle.' }
    $Bundle = $found.FullName
}
if (-not (Test-Path -LiteralPath $Bundle -PathType Leaf)) { throw "There is no bundle at $Bundle" }
if (-not (Test-Path -LiteralPath $Key -PathType Leaf)) { throw "The server's key is not at $Key. Name it with -Key." }

$sum = (Get-FileHash -LiteralPath $Bundle -Algorithm SHA256).Hash.ToLower()
$dir = '/root/page-update'
Write-Host "Bundle: $Bundle"
Write-Host "Server: $Name"
& ssh -i $Key "root@$Name" "rm -rf $dir && mkdir -m 700 $dir"
if ($LASTEXITCODE -ne 0) { throw 'The server did not let this computer in. Nothing was changed.' }
& scp -i $Key $Bundle "root@${Name}:$dir/page.tar.gz"
if ($LASTEXITCODE -ne 0) { throw 'The bundle was not copied. The page was not changed.' }
& ssh -i $Key "root@$Name" "cd $dir && echo '$sum  page.tar.gz' | sha256sum -c && tar xzf page.tar.gz && cd x64base-public-page && ./setup.sh $Name$(if ($withHome) { " $HomeName" })"
if ($LASTEXITCODE -ne 0) { throw 'setup.sh stopped; the reason is above. The programs from before are on the server in /opt/x64base.old.' }
& ssh -i $Key "root@$Name" "rm -rf $dir"

for ($try = 1; $try -le 10; ++$try) {
    if (Test-Page) { Move-SiteBranch; Write-Host "DONE. Open https://$(if ($withHome) { $HomeName } else { $Name })"; exit 0 }
    Start-Sleep -Seconds 3
}
Write-Host 'The new version is installed, but the page did not pass the look above. Send this text to Claude.'
exit 1
