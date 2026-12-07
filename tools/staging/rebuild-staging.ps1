# @dottalk.file v1
# subsystem: staging
# layer: tool
# owns: the staging rebuild: overlays development's PROMOTE.manifest projection onto C:\x64base, report-only unless -Execute
# project: project.x64base.runtime
# lane: AIF-092
# owner: member.derald
# status: candidate
# entry: pwsh tools/staging/rebuild-staging.ps1
# invoked_by: manual

<#
.SYNOPSIS
    Regenerate the recoverable staging repo (C:\x64base) from its verified
    public baseline plus development's PROMOTE.manifest.

.DESCRIPTION
    Staging is a build output, but it is not assumed to be valueless. Its
    committed public baseline can contain packaging, download, build, and
    historical artifacts that are intentionally absent from development, and
    its dirty layer can contain not-yet-reconciled work. A destructive fresh
    rebuild therefore requires a verified offline recovery escrow.

    THE RECIPE
        1. Verify a recovery manifest containing the exact public baseline,
           dirty-worktree preservation, and publication plan.
        2. Ensure C:\x64base is a clean clone of github/main at that baseline.
        3. Overlay every file matched by D:\code\ccode\PROMOTE.manifest that
           `git ls-files` reports as tracked in development (OI-018,
           651ce911a). .gitignore is never opened; the $deny regex below is a
           residual tripwire that must match no tracked file (see the guard
           after the dirty check).
        4. You review the git diff, commit, and push.

    WHAT IT REPORTS, and both halves matter because each is a way the plan can
    lie about itself:
        UNTRACKED, NOT PUBLISHED  -- a manifest glob matched a file git is not
                                     tracking, so it is dropped (OI-018).
        DIRTY, PUBLISHED ANYWAY   -- a tracked file whose worktree bytes differ
                                     from HEAD. It publishes, and what reaches
                                     main is the UNCOMMITTED version.

    `git ls-files` decides WHICH files travel. Nothing decides WHICH VERSION:
    Copy-Item takes the worktree bytes. So main can hold source that no commit
    in development explains. That is reported here, not refused -- see the
    block at the dirty check for why.

    This script does the file work. It does NOT commit or push -- that stays a
    deliberate, reviewed human step. It also never touches development; the
    authority tree is read-only here.

    REPORT-ONLY by default. Copies nothing without -Execute.

.PARAMETER Fresh
    Reset the staging working tree to origin/main before overlaying (discards
    the current working state). With -Execute, this is rejected unless
    -RecoveryManifest supplies a verified public-baseline escrow whose HEAD
    matches both staging and origin/main.

.PARAMETER RecoveryManifest
    Path to a dottalk.staging.public_baseline_escrow.v1 JSON manifest. Required
    for -Fresh -Execute. The bundle, archive, ledgers, dirty-state preservation,
    and Gate 5 overlay plan named by it are hash-verified before any reset.

.EXAMPLE
    .\tools\staging\rebuild-staging.ps1
    # report: what would be overlaid, and any deny-list violation

.EXAMPLE
.\tools\staging\rebuild-staging.ps1 -Fresh -Execute `
  -RecoveryManifest <public_baseline_escrow_manifest.json>
    # verify recovery, reset staging to main, overlay the manifest
#>

[CmdletBinding()]
param(
    # Defaults to the clone this script lives in (tools/staging -> root), not a
    # pinned drive letter: the development clone travels (CLAUDE.md, 2026-09-25).
    [string] $Dev      = (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)),
    [string] $Staging  = "C:\x64base",
    [string] $Remote   = "https://github.com/deraldg/x64base.git",
    [string] $Branch   = "main",
    [string] $RecoveryManifest,
    [switch] $Fresh,
    [switch] $StrictTracked,
    [switch] $Execute
)

$ErrorActionPreference = "Stop"

$dev = (Resolve-Path -LiteralPath $Dev).Path.TrimEnd('\')
if (-not (Test-Path -LiteralPath (Join-Path $dev "PROMOTE.manifest"))) {
    throw "No PROMOTE.manifest in development root: $dev"
}

function Get-VerifiedEscrow {
    param([string] $ManifestPath)

    if (-not $ManifestPath) {
        throw "-Fresh -Execute requires -RecoveryManifest; staging recovery must be proven before reset."
    }
    $resolved = (Resolve-Path -LiteralPath $ManifestPath).Path
    $escrow = Get-Content -LiteralPath $resolved -Raw | ConvertFrom-Json
    if ($escrow.schema -ne 'dottalk.staging.public_baseline_escrow.v1') {
        throw "Unsupported recovery manifest schema: $($escrow.schema)"
    }
    if ($escrow.status -ne 'RECOVERY_VERIFIED_RESET_AUTHORIZATION_SEPARATE') {
        throw "Recovery manifest is not in the verified recovery state: $($escrow.status)"
    }
    $base = Split-Path -Parent $resolved
    $checks = @(
        @($escrow.artifacts.archive, $escrow.artifacts.archive_sha256, 'archive'),
        @($escrow.artifacts.bundle, $escrow.artifacts.bundle_sha256, 'bundle'),
        @($escrow.artifacts.baseline_ledger, $escrow.artifacts.baseline_ledger_sha256, 'baseline ledger'),
        @($escrow.artifacts.public_only_ledger, $escrow.artifacts.public_only_ledger_sha256, 'public-only ledger'),
        @($escrow.artifacts.dirty_preservation, $escrow.artifacts.dirty_preservation_sha256, 'dirty-state preservation'),
        @($escrow.artifacts.gate5_overlay_plan, $escrow.artifacts.gate5_overlay_plan_sha256, 'Gate 5 overlay plan')
    )
    if ($escrow.artifacts.ignored_preservation) {
        $checks += ,@($escrow.artifacts.ignored_preservation, $escrow.artifacts.ignored_preservation_sha256, 'ignored-state preservation')
    }
    foreach ($check in $checks) {
        $path = Join-Path $base $check[0]
        if (-not (Test-Path -LiteralPath $path -PathType Leaf)) {
            throw "Recovery $($check[2]) is missing: $path"
        }
        $actual = (Get-FileHash -Algorithm SHA256 -LiteralPath $path).Hash
        if ($actual -ne $check[1]) {
            throw "Recovery $($check[2]) hash mismatch: expected $($check[1]), found $actual"
        }
    }

    $dirtyManifestPath = Join-Path $base $escrow.artifacts.dirty_preservation
    $dirtyManifest = Get-Content -LiteralPath $dirtyManifestPath -Raw | ConvertFrom-Json
    if ($dirtyManifest.schema -ne 'dottalk.staging.dirty_worktree_preservation.v1') {
        throw "Unsupported dirty-state preservation schema: $($dirtyManifest.schema)"
    }
    $dirtyRoot = Split-Path -Parent $dirtyManifestPath
    $dirtyLedgerPath = Join-Path $dirtyRoot $dirtyManifest.file_manifest
    $dirtyLedgerHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $dirtyLedgerPath).Hash
    if ($dirtyLedgerHash -ne $dirtyManifest.file_manifest_sha256) {
        throw "Dirty-state file ledger hash mismatch."
    }
    $dirtyRows = @(Import-Csv -LiteralPath $dirtyLedgerPath)
    if ($dirtyRows.Count -ne $dirtyManifest.dirty_paths) {
        throw "Dirty-state row count mismatch: expected $($dirtyManifest.dirty_paths), found $($dirtyRows.Count)"
    }
    foreach ($row in $dirtyRows) {
        $backup = Join-Path $dirtyRoot $row.backup_path
        $backupHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $backup).Hash
        if ($backupHash -ne $row.backup_sha256) {
            throw "Dirty-state backup hash mismatch: $($row.path)"
        }
    }

    $publicOnlyPath = Join-Path $base $escrow.artifacts.public_only_ledger
    $publicOnlyRows = @(Import-Csv -LiteralPath $publicOnlyPath)
    if ($publicOnlyRows.Count -ne $escrow.counts.public_baseline_only) {
        throw "Public-baseline-only row count mismatch."
    }

    $ignoredRoot = $null
    $ignoredRows = @()
    if ($escrow.artifacts.ignored_preservation) {
        $ignoredManifestPath = Join-Path $base $escrow.artifacts.ignored_preservation
        $ignoredManifest = Get-Content -LiteralPath $ignoredManifestPath -Raw | ConvertFrom-Json
        if ($ignoredManifest.schema -ne 'dottalk.staging.ignored_worktree_preservation.v1') {
            throw "Unsupported ignored-state preservation schema: $($ignoredManifest.schema)"
        }
        $ignoredRoot = Split-Path -Parent $ignoredManifestPath
        $ignoredLedgerPath = Join-Path $ignoredRoot $ignoredManifest.file_manifest
        $ignoredLedgerHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $ignoredLedgerPath).Hash
        if ($ignoredLedgerHash -ne $ignoredManifest.file_manifest_sha256) {
            throw "Ignored-state file ledger hash mismatch."
        }
        $ignoredRows = @(Import-Csv -LiteralPath $ignoredLedgerPath)
        if ($ignoredRows.Count -ne $ignoredManifest.ignored_files) {
            throw "Ignored-state row count mismatch."
        }
        foreach ($row in $ignoredRows) {
            $backup = Join-Path $ignoredRoot $row.backup_path
            if ((Get-FileHash -Algorithm SHA256 -LiteralPath $backup).Hash -ne $row.backup_sha256) {
                throw "Ignored-state backup hash mismatch: $($row.path)"
            }
        }
    }

    return [pscustomobject]@{
        Manifest = $escrow
        Path = $resolved
        DirtyRoot = $dirtyRoot
        DirtyRows = $dirtyRows
        IgnoredRoot = $ignoredRoot
        IgnoredRows = $ignoredRows
        PublicOnlyRows = $publicOnlyRows
    }
}

$verifiedEscrow = $null
if ($Fresh -and $Execute) {
    $verifiedEscrow = Get-VerifiedEscrow -ManifestPath $RecoveryManifest
    if (-not (Test-Path -LiteralPath (Join-Path $Staging '.git'))) {
        throw "Recovery-bound -Fresh requires the existing staging Git repository for HEAD verification."
    }
    $gitSafeDirectory = $Staging.Replace('\', '/')
    $currentHead = git -c "safe.directory=$gitSafeDirectory" -C $Staging rev-parse HEAD
    if ($currentHead -ne $verifiedEscrow.Manifest.head) {
        throw "Staging HEAD does not match recovery manifest: expected $($verifiedEscrow.Manifest.head), found $currentHead"
    }
    Write-Host "Recovery escrow verified: $($verifiedEscrow.Path)" -ForegroundColor Green
    Write-Host "Recovery baseline:        $currentHead" -ForegroundColor Green
}

Write-Host "Development (read-only): $dev"
Write-Host "Staging (rebuild):       $Staging"
Write-Host "Mode:                    $(if ($Execute) { 'EXECUTE' } else { 'REPORT-ONLY' })"
Write-Host ""

# ---------------------------------------------------------------------------
# 1. Baseline: staging must be a clone of github/<branch>.
# ---------------------------------------------------------------------------
$hasGit = Test-Path -LiteralPath (Join-Path $Staging ".git")

if (-not $hasGit) {
    Write-Host "Staging has no .git -- it must be cloned from the remote." -ForegroundColor Yellow
    Write-Host "  git clone $Remote `"$Staging`""
    if ($Execute) {
        if (Test-Path -LiteralPath $Staging) {
            throw "$Staging exists but is not a git repo. Move or remove it, then re-run; the script will not overwrite an unknown directory."
        }
        git clone $Remote $Staging
    } else {
        Write-Host "  (report-only: not cloned)"
        Write-Host ""
        Write-Host "Re-run with -Execute to clone, or clone by hand, then re-run." -ForegroundColor Yellow
        # Continue into the manifest report so you can still see the plan.
    }
} elseif ($Fresh) {
    Write-Host "-Fresh: resetting staging working tree to origin/$Branch (discards uncommitted staging state)." -ForegroundColor Yellow
    if ($Execute) {
        Push-Location $Staging
        try {
            git -c "safe.directory=$gitSafeDirectory" fetch origin $Branch
            $fetchedHead = git -c "safe.directory=$gitSafeDirectory" rev-parse "origin/$Branch"
            if ($fetchedHead -ne $verifiedEscrow.Manifest.head) {
                throw "Fetched origin/$Branch moved beyond the recovery baseline. Create a new escrow before reset. Expected $($verifiedEscrow.Manifest.head), found $fetchedHead"
            }
            git -c "safe.directory=$gitSafeDirectory" checkout $Branch
            git -c "safe.directory=$gitSafeDirectory" reset --hard "origin/$Branch"
            git -c "safe.directory=$gitSafeDirectory" clean -fdx -e ".git"    # remove untracked cruft an AI may have left

            $restoredDirty = 0
            foreach ($row in $verifiedEscrow.DirtyRows) {
                $src = Join-Path $verifiedEscrow.DirtyRoot $row.backup_path
                $dst = Join-Path $Staging $row.path
                $dstDir = Split-Path -Parent $dst
                if (-not (Test-Path -LiteralPath $dstDir)) {
                    New-Item -ItemType Directory -Force -Path $dstDir | Out-Null
                }
                Copy-Item -LiteralPath $src -Destination $dst -Force
                $restoredDirty++
            }
            Write-Host "Restored $restoredDirty preserved dirty-layer files before publication overlay." -ForegroundColor Green

            $restoredIgnored = 0
            foreach ($row in $verifiedEscrow.IgnoredRows) {
                $src = Join-Path $verifiedEscrow.IgnoredRoot $row.backup_path
                $dst = Join-Path $Staging $row.path
                $dstDir = Split-Path -Parent $dst
                if (-not (Test-Path -LiteralPath $dstDir)) {
                    New-Item -ItemType Directory -Force -Path $dstDir | Out-Null
                }
                Copy-Item -LiteralPath $src -Destination $dst -Force
                $restoredIgnored++
            }
            Write-Host "Restored $restoredIgnored preserved ignored-layer files before publication overlay." -ForegroundColor Green
        } finally { Pop-Location }
    } else {
        Write-Host "  (report-only: not reset)"
    }
}

# ---------------------------------------------------------------------------
# 2. Read the manifest, expand globs against development.
# ---------------------------------------------------------------------------
$manifest = Get-Content -LiteralPath (Join-Path $dev "PROMOTE.manifest") |
    ForEach-Object { $_.Trim() } |
    Where-Object { $_ -and -not $_.StartsWith('#') }

# The .gitignore deny-list, as a hard guard. Mirrors the patterns that must
# never publish, regardless of what a manifest glob happens to sweep in.
$deny = '(\.cdx\.d[\\/])|([\\/]lmdb[\\/])|([\\/]og[\\/])|(\.exe$)|([\\/]backups?[\\/])|(\.bak)|(\.save)|(\.before_mdo_)|(\.mdb$)|([\\/]zz_)|([\\/]table\.cnx$)|([\\/]table\.cdx$)|(mixed\.workspace)'

$plan   = New-Object System.Collections.ArrayList
$misses = New-Object System.Collections.ArrayList
$denied = New-Object System.Collections.ArrayList

# OI-018. The $deny regex above calls itself "the .gitignore deny-list". It is not:
# .gitignore carries 185 rules, $deny carries 13, nothing keeps the two in step, and
# this script never opens .gitignore. Both are approximations of a question git answers
# exactly -- `git ls-files` is the settled, reviewed answer to "is this in the repo?",
# so this intersection REPLACES the regex rather than joining it.
# Measured 2026-09-12: $deny blocks ZERO tracked files; 545 untracked files reached
# main under the old behaviour, including three zero-byte launcher stubs.
$tracked = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
& git -C $dev -c core.quotepath=false ls-files | ForEach-Object {
    [void]$tracked.Add(($_ -replace '/', '\'))
}
if ($tracked.Count -eq 0) {
    throw "git ls-files returned nothing for $dev. Refusing to overlay: an empty tracked set would silently drop the entire payload."
}
Write-Host "Tracked files in development: $($tracked.Count)" -ForegroundColor DarkGray

foreach ($entry in $manifest) {
    $full = Join-Path $dev $entry
    $hits = @(Get-ChildItem -Path $full -File -Recurse:$false -ErrorAction SilentlyContinue)

    if ($entry -match '\*\*') {
        # `**` is NOT a recursive glob to Get-ChildItem -Path. It is resolved as an
        # ordinary single-level wildcard, so `**/*.text` joined onto the dev root
        # matched NOTHING while docs/ai-friendly/DOTTALKPP_DOT_TEXT_CONVENTION.text
        # sat tracked two levels down -- the AIF-093 "chosen to travel" marker, which
        # .gitignore carries an explicit `!**/*.text` guard for, and which had
        # consequently never once travelled. Measured 2026-08-21: present in
        # development, absent from main.
        #
        # Split the pattern and let -Recurse do the walking, which is what the entry
        # always meant. The old code reported this as an entry that "matched nothing",
        # a phrasing that reads as "there are none of these" rather than "a file you
        # deliberately marked was missed" -- absence and failure returning one answer.
        $leaf = Split-Path $entry -Leaf
        $base = Split-Path $entry -Parent
        $base = if ([string]::IsNullOrWhiteSpace($base) -or $base -match '^\*\*[\\/]?$') { $dev }
                else { Join-Path $dev ($base -replace '[\\/]?\*\*[\\/]?$','') }
        $hits = @(Get-ChildItem -LiteralPath $base -Filter $leaf -File -Recurse -ErrorAction SilentlyContinue)
    }
    elseif (Test-Path -LiteralPath $full -PathType Container) {
        $hits = @(Get-ChildItem -Path $full -File -Recurse -ErrorAction SilentlyContinue)
    }

    if (-not $hits) { [void]$misses.Add($entry); continue }
    foreach ($h in $hits) {
        $rel = $h.FullName.Substring($dev.Length + 1)
        if ($rel -match $deny) { [void]$denied.Add($rel); continue }   # guard: never publish
        [void]$plan.Add([pscustomobject]@{ Rel = $rel; Entry = $entry; Bytes = $h.Length })
    }
}

$plan = @($plan | Sort-Object Rel -Unique)

# ---------------------------------------------------------------------------
# OI-018: a manifest glob may only publish a file git is tracking.
# Narrow, and SAY WHAT WAS DROPPED. This file already learned once -- see the `**`
# note above -- that absence and failure must not return one answer. Dropping
# hundreds of files in silence is that same mistake with the polarity flipped.
# ---------------------------------------------------------------------------
$dropped = @($plan | Where-Object { -not $tracked.Contains($_.Rel) })
$plan    = @($plan | Where-Object {      $tracked.Contains($_.Rel) })

if ($dropped.Count) {
    Write-Host ""
    Write-Host "UNTRACKED, NOT PUBLISHED ($($dropped.Count) files) -- OI-018" -ForegroundColor Yellow
    Write-Host "  A manifest glob matched these; git is not tracking them." -ForegroundColor DarkGray
    Write-Host "  Each one is source to add, derived to ignore, or scratch to remove." -ForegroundColor DarkGray
    $dropped | Group-Object Entry | Sort-Object Count -Descending |
        ForEach-Object { Write-Host ("  {0,5}  {1}" -f $_.Count, $_.Name) }
    $droppedLog = Join-Path $dev "tmp\overlay_untracked.txt"
    $null = New-Item -ItemType Directory -Force -Path (Split-Path -Parent $droppedLog)
    $dropped | ForEach-Object { "{0}`t{1}" -f $_.Entry, $_.Rel } |
        Set-Content -Encoding UTF8 -LiteralPath $droppedLog
    Write-Host "  full list: $droppedLog" -ForegroundColor DarkGray
    Write-Host ""
    if ($StrictTracked) {
        throw "Refusing to overlay: -StrictTracked, and $($dropped.Count) manifest match(es) are untracked."
    }
}

# ---------------------------------------------------------------------------
# DIRTY, PUBLISHED ANYWAY.
# See claude/FINDING_THE_OVERLAY_GATES_ON_MEMBERSHIP_NOT_ON_CONTENT.md
#
# `git ls-files` above answers WHICH files publish. NOTHING ANSWERED WHICH
# VERSION. Copy-Item takes the worktree bytes, so a tracked file carrying
# uncommitted edits publishes those edits, and main ends up holding source that
# no commit in development explains.
#
# MEASURED 2026-09-13: the AIF-161 durable_sync fix and GROUPCOMMIT's
# registration were live on origin/main a full day BEFORE b3177b3b3 committed
# them to development. They had sat dirty in the worktree across a publish.
# Nothing was wrong with the code. What was wrong is that review happens at
# commit, and those bytes reached the public repository without passing it.
#
# REPORTING, NOT REFUSING, and that is a ruling rather than a half-measure.
# Development's worktree is dirty nearly always -- 28 files the day this was
# written, from a lane six days old -- so a hard refusal would block almost
# every publish on an unrelated lane's tidiness. -StrictTracked already exists
# for an operator who wants the stricter contract. This block exists so the
# condition is never SILENT, which is the half this project treats as the
# defect.
#
# A FAILED CHECK MUST NOT READ AS A CLEAN ONE. If git cannot answer, this says
# UNMEASURED rather than printing the reassuring line -- the same rule the
# untracked block above was written under.
# ---------------------------------------------------------------------------
$dirtyRaw = @(& git -C $dev -c core.quotepath=false diff HEAD --name-only)
if ($LASTEXITCODE -ne 0) {
    Write-Host ""
    Write-Host "DIRTY CHECK: UNMEASURED -- 'git diff HEAD' failed in $dev." -ForegroundColor Red
    Write-Host "  This is not a clean result. Nothing is known about whether the" -ForegroundColor Red
    Write-Host "  overlay is about to publish uncommitted work." -ForegroundColor Red
    Write-Host ""
}
else {
    $dirtyRel = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
    foreach ($d in $dirtyRaw) { if ($d) { [void]$dirtyRel.Add(($d -replace '/', '\')) } }

    $dirtyPublished = @($plan | Where-Object { $dirtyRel.Contains($_.Rel) } | Sort-Object Rel)

    if ($dirtyPublished.Count) {
        Write-Host ""
        Write-Host "DIRTY, PUBLISHED ANYWAY ($($dirtyPublished.Count) files)" -ForegroundColor Yellow
        Write-Host "  Tracked, so they travel -- but their worktree bytes differ from HEAD." -ForegroundColor DarkGray
        Write-Host "  What reaches main is the UNCOMMITTED version, and no commit in" -ForegroundColor DarkGray
        Write-Host "  development explains it. Commit them first, or publish knowing main" -ForegroundColor DarkGray
        Write-Host "  will be ahead of its own history." -ForegroundColor DarkGray

        $show = [Math]::Min($dirtyPublished.Count, 40)
        $dirtyPublished | Select-Object -First $show |
            ForEach-Object { Write-Host ("         {0}" -f $_.Rel) }
        if ($dirtyPublished.Count -gt $show) {
            Write-Host ("         ... and {0} more" -f ($dirtyPublished.Count - $show)) -ForegroundColor DarkGray
        }

        $dirtyLog = Join-Path $dev "tmp\overlay_dirty.txt"
        $null = New-Item -ItemType Directory -Force -Path (Split-Path -Parent $dirtyLog)
        $dirtyPublished | ForEach-Object { $_.Rel } |
            Set-Content -Encoding UTF8 -LiteralPath $dirtyLog
        Write-Host "  full list: $dirtyLog" -ForegroundColor DarkGray
        Write-Host ""
    }
    else {
        Write-Host "Dirty files in the overlay plan: none -- every byte published has a commit behind it." -ForegroundColor DarkGray
    }
}

# ---------------------------------------------------------------------------
# Hard guard -- now reachable.
# The old form tested $plan for $deny matches. That was UNREACHABLE: the loop above
# already `continue`d on the same regex, so this could only ever report success.
# The live invariant is a different claim and worth a throw: NO TRACKED FILE SHOULD
# EVER MATCH $deny. Measured 2026-09-12 across the whole repo -- exactly one tracked
# file matches (tests/CMakeLists.txt.save.txt) and no manifest glob reaches it.
# If this fires, $deny has started doing work `git ls-files` would not, and the claim
# in the comment beside $tracked above is no longer true. Read it before silencing.
# ---------------------------------------------------------------------------
$leak = @($denied | Sort-Object -Unique | Where-Object { $tracked.Contains($_) })
if ($leak.Count) {
    $leak | ForEach-Object { Write-Error "DENY-LIST BLOCKS A TRACKED FILE: $_" }
    throw "Refusing to overlay: deny-list guard caught $($leak.Count) TRACKED file(s). See OI-018."
}

# ---------------------------------------------------------------------------
# 3. Report / execute the overlay.
# ---------------------------------------------------------------------------
$mb = [math]::Round((($plan | Measure-Object Bytes -Sum).Sum) / 1MB, 2)
Write-Host ""
Write-Host "Overlay plan: $($plan.Count) files, $mb MB" -ForegroundColor Cyan
$plan | Group-Object { ($_.Rel -split '[\\/]')[0] } | Sort-Object Count -Desc |
    Format-Table @{L='Top-level';E={$_.Name}}, Count -AutoSize | Out-String | Write-Host

if ($misses.Count) {
    Write-Warning "Manifest entries that matched nothing in development:"
    $misses | ForEach-Object { Write-Warning "    $_" }
    Write-Host ""
}

if (-not $Execute) {
    Write-Host "REPORT-ONLY. Nothing copied. Re-run with -Execute." -ForegroundColor Yellow
    return
}

if (-not (Test-Path -LiteralPath (Join-Path $Staging ".git"))) {
    throw "Staging is not a git clone yet. Re-run with -Execute after the clone step, or clone by hand."
}

$copied = 0
foreach ($item in $plan) {
    $src = Join-Path $dev     $item.Rel
    $dst = Join-Path $Staging $item.Rel
    $dir = Split-Path -Parent $dst
    if (-not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
    Copy-Item -LiteralPath $src -Destination $dst -Force
    $copied++
}

$publicOnlyFindings = @()
if ($verifiedEscrow) {
    foreach ($row in $verifiedEscrow.PublicOnlyRows) {
        $path = Join-Path $Staging $row.path
        if (-not (Test-Path -LiteralPath $path -PathType Leaf)) {
            $publicOnlyFindings += "MISSING $($row.path)"
            continue
        }
        $actual = (Get-FileHash -Algorithm SHA256 -LiteralPath $path).Hash
        if ($actual -ne $row.baseline_sha256) {
            $publicOnlyFindings += "DRIFT $($row.path)"
        }
    }
}
if ($publicOnlyFindings.Count) {
    $publicOnlyFindings | ForEach-Object { Write-Error "PUBLIC-BASELINE RECOVERY FAILURE: $_" }
    throw "Public-baseline-only verification failed for $($publicOnlyFindings.Count) file(s)."
}

Write-Host "Overlaid $copied files ($mb MB) onto $Staging" -ForegroundColor Green

# ---------------------------------------------------------------------------
# Local-path guard (added 2026-08-13).
#
# The development tree is gated by prepush_gate.py; C:\x64base is NOT, so this
# overlay was the one boundary where a machine-absolute path could reach the
# public repository with nothing checking. It did: mcc_vfp.dtschema published
# every AREA line as D:\code\ccode\...\indexes\x32\*.cnx, which cannot resolve
# on any machine but this one, and two .dts headers named host scripts under
# D:\code\. Found by the owner AFTER the push, which is the wrong order.
#
# Pattern comes from tools/common/local_paths.json -- the one authority, shared
# with the Python callers. It is NOT restated here.
#
# It said "four detectors, and a fifth would be the defect" when written. A
# re-review counted NINE, and found that seven of them -- including this guard
# as first written -- matched only [A-Za-z]: drive letters. Agents on this
# project run under WSL and in mounted sandboxes, so a leaked
# /mnt/d/code/ccode would have passed every check. The JSON's dev_roots_only
# pattern covers both spellings.
#
# Report-only by design. It runs after the copy so it sees exactly what was
# written, and it names files rather than refusing: some absolute paths are
# legitimate (ops/Setup-VDisk.ps1 documents host disk layout, and prose that
# quotes engine output is evidence). The judgement stays with the person.
# ---------------------------------------------------------------------------
$leakExt = @('.dts','.dtschema','.dtschemas','.ps1','.sh','.txt','.md','.csv','.ini','.json','.cob','.html')
$leakSpecPath = Join-Path $PSScriptRoot '..\common\local_paths.json'
if (-not (Test-Path -LiteralPath $leakSpecPath)) {
    throw "Local-path guard: tools/common/local_paths.json not found at $leakSpecPath. " +
          "Do not fall back to an inline pattern -- that is how nine of them accumulated."
}
$leakPattern = (Get-Content -LiteralPath $leakSpecPath -Raw | ConvertFrom-Json).patterns.dev_roots_only.regex
$leakHits = @()
foreach ($item in $plan) {
    $rel = $item.Rel
    $ext = [System.IO.Path]::GetExtension($rel).ToLowerInvariant()
    if ($leakExt -notcontains $ext) { continue }
    $full = Join-Path $Staging $rel
    if (-not (Test-Path -LiteralPath $full)) { continue }
    $text = Get-Content -LiteralPath $full -Raw -ErrorAction SilentlyContinue
    if ($null -eq $text) { continue }
    foreach ($m in [regex]::Matches($text, $leakPattern)) {
        $leakHits += [pscustomobject]@{ File = $rel; Path = $m.Value }
    }
}
if ($leakHits.Count) {
    Write-Host ""
    Write-Host "LOCAL-PATH GUARD: $($leakHits.Count) machine-absolute path(s) in $($leakHits.File | Select-Object -Unique | Measure-Object | Select-Object -ExpandProperty Count) overlaid file(s)" -ForegroundColor Yellow
    $leakHits | Group-Object File | ForEach-Object {
        Write-Host ("  {0}" -f $_.Name) -ForegroundColor Yellow
        $_.Group.Path | Select-Object -Unique | Select-Object -First 3 | ForEach-Object { Write-Host "      $_" }
    }
    Write-Host "  Scripts and schemas must use relative paths unless there is a stated reason." -ForegroundColor Yellow
    Write-Host "  These publish to a repository other people clone; a D: path resolves on this machine only."
} else {
    Write-Host "Local-path guard: clean -- no machine-absolute paths in the overlaid text files." -ForegroundColor Green
}
if ($verifiedEscrow) {
    Write-Host "Verified $($verifiedEscrow.PublicOnlyRows.Count) public-baseline-only files after overlay." -ForegroundColor Green
}
Write-Host ""
Write-Host "NEXT -- review and publish (staging git, your call):" -ForegroundColor Cyan
Write-Host "  cd $Staging"
Write-Host "  git status --short"
Write-Host "  git add -A"
Write-Host "  git diff --cached --name-only | Select-String '\.cdx\.d|[/\\]lmdb[/\\]|\.mdb`$|[/\\]og[/\\]|\.exe`$'"
Write-Host "  #   ^ MUST print nothing"
Write-Host "  git commit -m '<what changed>'"
Write-Host "  git push origin $Branch"
