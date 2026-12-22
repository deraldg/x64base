# @dottalk.file v1
# subsystem: coordination
# layer: launcher
# owns: publishing x64base.com while holding the site conch
# project: project.x64base.runtime
# lane: AIF-195
# owner: member.derald
# status: candidate
# entry: .\Publish-Site.ps1 -DryRun
# invoked_by: the maintainer, or a Claude session with the owner's go to publish
# Publish-Site.ps1 -- publish x64base.com, one publisher at a time.
#
#   .\Publish-Site.ps1 -DryRun     take the site conch, run the checks, give it back; publishes nothing
#   .\Publish-Site.ps1             take the site conch, publish, give it back
#
# The publish itself is the site tree's `npm run publish:github-pages`, which
# refuses to run without the conch (owner "yea" 2026-12-22). This script takes
# git:x64base-site through tools/git/Assert-GitReady.ps1, which renews it for as
# long as the publish runs. While it is held, .\PR-Queue.ps1 holds site PRs back.
# It stops first if the engine tree the site is checked against is behind
# origin/development: release 165 failed once that way (2026-12-22, 26 behind).
# Daemon down: a loud warning, then on under the local checks (ruling C-j);
# -RequireConch stops instead. Publishing needs the owner's go each time.
[CmdletBinding()]
param(
  [string]$SiteRoot = 'D:\dev\x64base-site',
  [string]$SiteBranch = 'claude/project-thread-s6mew5',
  [switch]$RequireConch,
  [switch]$DryRun
)
$env:GIT_PAGER = 'cat'
$lib = Join-Path $PSScriptRoot 'tools/git/Assert-GitReady.ps1'
. $lib
$back = (Get-Location).Path
# The site build compares its diagrams with this engine tree
# (scripts/check-image-sources.mjs reads the same variable).
$engine = if ($env:X64BASE_CCODE_ROOT) { $env:X64BASE_CCODE_ROOT } else { $PSScriptRoot }
git -C $engine fetch --quiet origin development
if ($LASTEXITCODE -ne 0) { throw "STOP: could not fetch development in $engine (exit $LASTEXITCODE)." }
$behind = git -C $engine rev-list --count HEAD..FETCH_HEAD
if ($LASTEXITCODE -ne 0) { throw "STOP: could not compare $engine with development (exit $LASTEXITCODE)." }
if ([int]$behind -gt 0) {
  throw "STOP: $engine is $behind commit(s) behind development. Run .\Sync-Development.ps1 there, then publish."
}
try {
  Assert-GitReady -Repo $SiteRoot -Branch $SiteBranch -Conch -ConchKey 'git:x64base-site' `
    -ConchReason 'publish x64base.com' -RequireConch:$RequireConch
  $env:X64BASE_CONCH_LIB = $lib
  if (-not $global:X64ConchState) { $env:X64BASE_PUBLISH_NO_CONCH = '1' }
  if ($DryRun) {
    npm run check:publish-matrix
    # npm is a .ps1 on Windows, so a failure there does not throw by itself.
    if ($LASTEXITCODE -ne 0) { throw "STOP: not ready to publish (exit $LASTEXITCODE)." }
    Write-Host 'DRY RUN OK: nothing published.'
  } else {
    npm run publish:github-pages
    if ($LASTEXITCODE -ne 0) { throw "STOP: the publish failed (exit $LASTEXITCODE)." }
  }
} finally {
  Release-Conch
  Remove-Item Env:\X64BASE_CONCH_LIB, Env:\X64BASE_PUBLISH_NO_CONCH -ErrorAction SilentlyContinue
  Set-Location -LiteralPath $back
}
