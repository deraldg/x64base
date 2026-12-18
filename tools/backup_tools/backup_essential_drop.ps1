<#
.SYNOPSIS
  Essential project-tree backup: source plus non-regenerable artifacts.

.DESCRIPTION
  Copies every tracked file from the current Git working tree, untracked
  source/configuration files, and non-regenerable documents and media -- even when
  those artifact types are ignored by Git. Known build/generated directories
  remain excluded.

  Use -ExtraPath for an unusual ignored asset, seed database, external deck, or
  other indispensable file/directory that cannot be regenerated.

  The default destination is:
      D:\backups

.EXAMPLE
  .\backup_essential_drop.ps1 -Plan
  .\backup_essential_drop.ps1 -Zip
  .\backup_essential_drop.ps1 -ExtraPath D:\dev\ProjectDeck,D:\data\seed.sqlite -Zip
#>

[CmdletBinding(SupportsShouldProcess = $true)]
param(
    [string]$RepoRoot = "",
    [string]$DropRoot = "",
    [string]$Label = "essential",
    [string[]]$ExtraPath = @(),
    [switch]$Plan,
    [switch]$Zip
)

$ErrorActionPreference = "Stop"
$IsWhatIf = [bool]$WhatIfPreference

function Resolve-RepositoryRoot {
    param([string]$RequestedRoot)

    $start = if ([string]::IsNullOrWhiteSpace($RequestedRoot)) { $PSScriptRoot } else { $RequestedRoot }
    $start = (Resolve-Path -LiteralPath $start).Path
    $root = (& git -C $start rev-parse --show-toplevel 2>$null | Select-Object -First 1)
    if ($LASTEXITCODE -ne 0 -or [string]::IsNullOrWhiteSpace($root)) {
        $script:GitAvailable = $false
        return $start
    }
    $script:GitAvailable = $true
    return (Resolve-Path -LiteralPath ($root.Trim())).Path
}

function Resolve-DropRoot {
    param([string]$RequestedRoot)

    if (-not [string]::IsNullOrWhiteSpace($RequestedRoot)) {
        return [System.IO.Path]::GetFullPath($RequestedRoot)
    }
    return [System.IO.Path]::GetFullPath('D:\backups')
}

function Test-UnderPath {
    param([string]$Child, [string]$Parent)

    $childFull = [System.IO.Path]::GetFullPath($Child).TrimEnd('\', '/')
    $parentFull = [System.IO.Path]::GetFullPath($Parent).TrimEnd('\', '/')
    return $childFull.Equals($parentFull, [System.StringComparison]::OrdinalIgnoreCase) -or
           $childFull.StartsWith(
        $parentFull + [System.IO.Path]::DirectorySeparatorChar,
        [System.StringComparison]::OrdinalIgnoreCase
    )
}

function Test-ExcludedRelativePath {
    param([string]$RelativePath)

    $p = $RelativePath.Replace('\', '/')
    return $p -match '(^|/)(\.git|\.vs|\.vscode|node_modules|\.next|out|dist|build[^/]*|vcpkg_installed|_drops|logs|tmp|__pycache__|\.gh-pages-deploy|\.sites-artifact)(/|$)' -or
           $p -match '(^|/)docs/manuals/developer/manualgen/generated(/|$)' -or
           $p -match '(^|/)dottalkpp/data/(dbf|indexes|lmdb|tmp|logs|lms|m365)(/|$)'
}

function Convert-ToSafeRelativePath {
    param([string]$RelativePath)

    $parts = $RelativePath -split '[\\/]'
    for ($i = 0; $i -lt $parts.Count; $i++) {
        $name = $parts[$i].TrimEnd('.', ' ')
        $base = [System.IO.Path]::GetFileNameWithoutExtension($name)
        if ($base -match '^(?i:CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])$') {
            $name = '_device_' + $name
        }
        $parts[$i] = $name
    }
    return ($parts -join [System.IO.Path]::DirectorySeparatorChar)
}

function Ensure-Directory {
    param([string]$Path)
    if (-not (Test-Path -LiteralPath $Path)) {
        New-Item -ItemType Directory -Path $Path -Force -WhatIf:$IsWhatIf | Out-Null
    }
}

$RepoRoot = Resolve-RepositoryRoot $RepoRoot
$DropRoot = Resolve-DropRoot $DropRoot
if (Test-UnderPath -Child $DropRoot -Parent $RepoRoot) {
    throw "DropRoot must be outside the repository: $DropRoot"
}

$essentialExtensions = [System.Collections.Generic.HashSet[string]]::new(
    [System.StringComparer]::OrdinalIgnoreCase
)
@(
    '.c', '.cc', '.cpp', '.cxx', '.h', '.hh', '.hpp', '.hxx',
    '.ipp', '.inl', '.tpp', '.cmake', '.rc', '.def',
    '.py', '.pyi', '.ps1', '.psm1', '.sh', '.bash', '.bat', '.cmd',
    '.ts', '.tsx', '.js', '.jsx', '.mjs', '.cjs', '.css', '.scss',
    '.html', '.htm', '.sql', '.dts', '.erz', '.dtschema',
    '.json', '.jsonc', '.toml', '.yaml', '.yml', '.xml', '.ini', '.conf',
    '.md', '.mdx', '.txt', '.csv', '.tsv',
    '.sln', '.vcxproj', '.props', '.targets', '.filters',
    '.docx', '.pptx', '.xlsx', '.pdf', '.rtf',
    '.png', '.jpg', '.jpeg', '.gif', '.webp', '.bmp', '.tif', '.tiff',
    '.svg', '.ico', '.drawio', '.mmd', '.diff', '.patch'
) | ForEach-Object { [void]$essentialExtensions.Add($_) }

$specialNames = [System.Collections.Generic.HashSet[string]]::new(
    [System.StringComparer]::OrdinalIgnoreCase
)
@(
    'CMakeLists.txt', 'CMakePresets.json', 'Makefile', 'Dockerfile',
    'LICENSE', 'LICENSE.txt', '.gitignore', '.gitattributes', '.editorconfig',
    '.dockerignore', '.npmrc'
) | ForEach-Object { [void]$specialNames.Add($_) }

# Maps destination-relative path to source absolute path.
$files = [ordered]@{}
function Add-RepositoryFile {
    param([string]$RelativePath)

    if ([string]::IsNullOrWhiteSpace($RelativePath) -or (Test-ExcludedRelativePath $RelativePath)) { return }
    $source = Join-Path $RepoRoot $RelativePath
    if (Test-Path -LiteralPath $source -PathType Leaf) {
        $files[$RelativePath] = (Get-Item -LiteralPath $source).FullName
    }
}

if ($script:GitAvailable) {
    $tracked = @(& git -C $RepoRoot ls-files)
    if ($LASTEXITCODE -ne 0) { throw 'git ls-files failed.' }
    foreach ($relative in $tracked) { Add-RepositoryFile $relative }
}

# Sweep the repository for useful source and artifact types. This deliberately
# sees ignored Office/media files. The explicit directory walk prunes generated
# trees before entering them instead of crawling through node_modules or builds.
$pendingDirectories = [System.Collections.Generic.Stack[System.IO.DirectoryInfo]]::new()
$pendingDirectories.Push((Get-Item -LiteralPath $RepoRoot))
while ($pendingDirectories.Count -gt 0) {
    $directory = $pendingDirectories.Pop()

    foreach ($childDirectory in (Get-ChildItem -LiteralPath $directory.FullName -Directory -Force)) {
        $relativeDirectory = [System.IO.Path]::GetRelativePath($RepoRoot, $childDirectory.FullName)
        if (-not (Test-ExcludedRelativePath $relativeDirectory) -and
            -not ($childDirectory.Attributes -band [System.IO.FileAttributes]::ReparsePoint)) {
            $pendingDirectories.Push($childDirectory)
        }
    }

    foreach ($item in (Get-ChildItem -LiteralPath $directory.FullName -File -Force)) {
        $relative = [System.IO.Path]::GetRelativePath($RepoRoot, $item.FullName)
        if ($essentialExtensions.Contains($item.Extension) -or $specialNames.Contains($item.Name)) {
            $files[$relative] = $item.FullName
        }
    }
}

# Explicit extras override extension and ignore rules because the caller has
# identified them as indispensable. They are stored beneath extras/.
$extraNumber = 0
foreach ($requested in $ExtraPath) {
    if ([string]::IsNullOrWhiteSpace($requested)) { continue }
    if (-not (Test-Path -LiteralPath $requested)) { throw "ExtraPath not found: $requested" }
    $resolvedPath = (Resolve-Path -LiteralPath $requested).Path
    $resolved = Get-Item -LiteralPath $resolvedPath
    $extraNumber++
    $prefix = Join-Path 'extras' (('{0:D2}_{1}' -f $extraNumber, $resolved.Name))
    if ($resolved.PSIsContainer) {
        Get-ChildItem -LiteralPath $resolved.FullName -Recurse -File -Force |
            Where-Object { $_.FullName -notmatch '[\\/](\.git|node_modules|\.next|build[^\\/]*)[\\/]' } |
            ForEach-Object {
                $inside = [System.IO.Path]::GetRelativePath($resolved.FullName, $_.FullName)
                $files[(Join-Path $prefix $inside)] = $_.FullName
            }
    } else {
        $files[$prefix] = $resolved.FullName
    }
}

$timestamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$safeLabel = ($Label -replace '[^A-Za-z0-9_.-]+', '_').Trim('_')
if ([string]::IsNullOrWhiteSpace($safeLabel)) { $safeLabel = 'essential' }
$dropName = "dottalkpp_${safeLabel}_${timestamp}"
$outDir = Join-Path $DropRoot $dropName

if ($Plan -or $IsWhatIf) {
    Write-Host 'Essential drop plan'
    Write-Host "  RepoRoot : $RepoRoot"
    Write-Host "  Mode     : $(if ($script:GitAvailable) { 'Git-aware' } else { 'Directory scan (no .git found)' })"
    Write-Host "  DropRoot : $DropRoot"
    Write-Host "  Files    : $($files.Count)"
    $files.Keys |
        ForEach-Object { ($_ -split '[\\/]')[0] } |
        Group-Object | Sort-Object Name |
        ForEach-Object { Write-Host ("  {0}: {1}" -f $_.Name, $_.Count) }
    return
}

Ensure-Directory $DropRoot
Ensure-Directory $outDir

$manifestRows = [System.Collections.Generic.List[object]]::new()
foreach ($relative in ($files.Keys | Sort-Object)) {
    $source = $files[$relative]
    $storedRelative = Convert-ToSafeRelativePath $relative
    $destination = Join-Path $outDir $storedRelative
    Ensure-Directory (Split-Path -Parent $destination)

    if ($PSCmdlet.ShouldProcess($destination, "Copy $relative")) {
        Copy-Item -LiteralPath $source -Destination $destination -Force
    }

    $item = Get-Item -LiteralPath $source
    $manifestRows.Add([pscustomobject]@{
        Relative       = $relative
        StoredRelative = $storedRelative
        Source         = $item.FullName
        Bytes          = $item.Length
        LastWriteUtc   = $item.LastWriteTimeUtc.ToString('o')
        SHA256         = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash
    }) | Out-Null
}

$manifestRows | Export-Csv -NoTypeInformation -Encoding UTF8 -Path (Join-Path $outDir 'MANIFEST.csv')
if ($script:GitAvailable) {
    (& git -C $RepoRoot rev-parse HEAD) | Set-Content -Encoding UTF8 (Join-Path $outDir 'GIT_HEAD.txt')
    (& git -C $RepoRoot status --short --branch) | Set-Content -Encoding UTF8 (Join-Path $outDir 'GIT_STATUS.txt')
    (& git -C $RepoRoot diff --binary) | Set-Content -Encoding UTF8 (Join-Path $outDir 'GIT_WORKTREE.patch')
    (& git -C $RepoRoot diff --cached --binary) | Set-Content -Encoding UTF8 (Join-Path $outDir 'GIT_STAGED.patch')
} else {
    'Directory-scan backup; no Git metadata was found.' |
        Set-Content -Encoding UTF8 (Join-Path $outDir 'BACKUP_MODE.txt')
}

if ($Zip) {
    $zipPath = Join-Path $DropRoot ($dropName + '.zip')
    Compress-Archive -Path (Join-Path $outDir '*') -DestinationPath $zipPath -Force
}

Write-Host 'Essential drop complete'
Write-Host "  RepoRoot : $RepoRoot"
Write-Host "  Drop     : $outDir"
Write-Host "  Files    : $($manifestRows.Count)"
if ($Zip) { Write-Host "  Zip      : $zipPath" }
