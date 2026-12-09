[CmdletBinding()]
param(
    [string]$RepositoryRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path,
    [int]$PdfTimeoutSeconds = 300,
    # Directory holding developer_manual_assembled_v1.md (default: the
    # generated/assembled tree). Pass another to render a scratch assembly.
    [string]$AssembledDir = '',
    # Chromium executable for the PDF. Default: $env:X64BASE_CHROMIUM, else the
    # newest Chromium in the puppeteer cache (see Find-Chromium).
    [string]$Chromium = ''
)

$ErrorActionPreference = 'Stop'

$assembled = if ($AssembledDir) { (Resolve-Path $AssembledDir).Path } else {
    Join-Path $RepositoryRoot 'docs\manuals\developer\manualgen\generated\assembled'
}
$markdown = Join-Path $assembled 'developer_manual_assembled_v1.md'
$html = Join-Path $assembled 'developer_manual_v1.html'
$pdf = Join-Path $assembled 'developer_manual_v1.pdf'
$css = Join-Path $RepositoryRoot 'tools\manualgen\manual_render.css'

foreach ($required in @($markdown, $css)) {
    if (-not (Test-Path -LiteralPath $required -PathType Leaf)) {
        throw "Required manual-render input is missing: $required"
    }
}

# --resource-path: the assembler writes figure paths relative to the assembled
# Markdown (co-anchored diagrams, owner 2026-12-09). Pandoc resolves them
# against its resource path, which defaults to the CURRENT directory, not the
# file's, so without this the HTML silently embeds no figures.
$pandoc = (Get-Command pandoc -ErrorAction Stop).Source
& $pandoc $markdown `
    '--from=gfm' `
    '--to=html5' `
    '--standalone' `
    '--embed-resources' `
    "--resource-path=$assembled" `
    "--css=$css" `
    '--metadata=pagetitle:DotTalk++ / x64base Developer Manual' `
    "--output=$html"
if ($LASTEXITCODE -ne 0) {
    throw "Pandoc HTML render failed with exit code $LASTEXITCODE"
}

# The PDF is printed by Chromium, the open-source browser (owner ruling
# 2026-12-09: we build with the free, open-source tools we teach). This step
# used Microsoft Edge, which is free but not open source.
#
# Chromium builds live in the puppeteer cache that the website's Mermaid CLI
# already uses. A Chromium snapshot unpacks to ...\chrome-win\chrome.exe; a
# "Chrome for Testing" build unpacks to ...\chrome-win64\ and is Google Chrome,
# so it is deliberately NOT matched. To install a current Chromium:
#   npx @puppeteer/browsers install chromium@latest --path "$HOME\.cache\puppeteer"
function Find-Chromium {
    if ($Chromium) { return $Chromium }
    if ($env:X64BASE_CHROMIUM) { return $env:X64BASE_CHROMIUM }
    $cache = Join-Path $HOME '.cache\puppeteer'
    $found = foreach ($kind in @('chromium', 'chrome')) {
        $dir = Join-Path $cache $kind
        if (Test-Path -LiteralPath $dir) {
            Get-ChildItem -LiteralPath $dir -Directory | ForEach-Object {
                $exe = Join-Path $_.FullName 'chrome-win\chrome.exe'
                if (Test-Path -LiteralPath $exe -PathType Leaf) { Get-Item -LiteralPath $exe }
            }
        }
    }
    $found | Sort-Object { $_.VersionInfo.FileVersionRaw } -Descending |
        Select-Object -First 1 -ExpandProperty FullName
}
$browser = Find-Chromium
if (-not $browser -or -not (Test-Path -LiteralPath $browser -PathType Leaf)) {
    throw ('Chromium is required for the PDF render but was not found. Install it with: ' +
        'npx @puppeteer/browsers install chromium@latest --path "$HOME\.cache\puppeteer" ' +
        '(or pass -Chromium / set X64BASE_CHROMIUM).')
}
$browserVersion = (Get-Item -LiteralPath $browser).VersionInfo.ProductVersion
Write-Output "pdf-browser`tChromium $browserVersion`t$browser"

# MDO figure rule 5 (M2 part contract, "MDO figure presentation rule"): the
# build is not done until every figure passes the print check -- loaded, fits
# the column and one page, caption next, nothing overlapping. Run BEFORE the
# PDF so a failing layout never produces a PDF that looks finished.
$figureCheck = Join-Path $RepositoryRoot 'tools\manualgen\check_manual_figures.mjs'
$figureReport = Join-Path $assembled 'figure_check_v1.json'
$node = (Get-Command node -ErrorAction Stop).Source
& $node $figureCheck --html $html --chromium $browser --json $figureReport
if ($LASTEXITCODE -ne 0) {
    throw "Manual figure print check failed (exit $LASTEXITCODE); see $figureReport"
}

$profile = Join-Path $RepositoryRoot '.tmp\chromium-manual-render'
New-Item -ItemType Directory -Force -Path $profile | Out-Null
# A PDF left by an earlier render would satisfy the wait below at once.
if (Test-Path -LiteralPath $pdf -PathType Leaf) {
    Remove-Item -LiteralPath $pdf -Force
}
$htmlUri = [Uri]$html
& $browser `
    '--headless' `
    '--disable-gpu' `
    '--no-pdf-header-footer' `
    "--user-data-dir=$profile" `
    "--print-to-pdf=$pdf" `
    $htmlUri.AbsoluteUri
if ($LASTEXITCODE -ne 0) {
    throw "Chromium PDF render failed with exit code $LASTEXITCODE"
}

# The browser launcher can return before the headless process it hands off to
# has written the PDF (measured 2026-12-07 with Edge: the PDF landed ~14 s after
# the launcher exited, and the hash step below failed on a missing file). Wait
# until the file exists and its length holds steady across two polls.
$deadline = (Get-Date).AddSeconds($PdfTimeoutSeconds)
$lastLength = -1
while ($true) {
    if (Test-Path -LiteralPath $pdf -PathType Leaf) {
        $length = (Get-Item -LiteralPath $pdf).Length
        if ($length -gt 0 -and $length -eq $lastLength) {
            break
        }
        $lastLength = $length
    }
    if ((Get-Date) -gt $deadline) {
        throw "Chromium did not finish the PDF within $PdfTimeoutSeconds seconds: $pdf"
    }
    Start-Sleep -Seconds 2
}

foreach ($artifact in @($markdown, $html, $pdf)) {
    $item = Get-Item -LiteralPath $artifact
    $hash = (Get-FileHash -Algorithm SHA256 -LiteralPath $artifact).Hash
    Write-Output "$($item.Name)`t$($item.Length)`t$hash"
}
