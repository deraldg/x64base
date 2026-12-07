# Captures dev-41 RUNTIME evidence (owner approval 2026-12-07: vcpkg pybind11 +
# .\build_pydottalk.ps1). Writes: vcpkg classic install (no-op if present),
# build-pydottalk\ (gitignored /build-*/), and this evidence directory.
# Table opens go to a scratch COPY first; the tracked tables are opened only
# after the copy shows the open writes no sidecar. Every write outside those is
# detected by the before/after snapshots and reported.
param([string]$Out = 'docs/manuals/developer/evidence/dev-41', [ValidateSet('build','run','all')][string]$Phase = 'all')
$ErrorActionPreference = 'Continue'
Set-Location (git rev-parse --show-toplevel)
$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
$probe = 'docs/manuals/developer/evidence/dev-41/pydottalk_runtime_probe.py'
New-Item -ItemType Directory -Force -Path $Out | Out-Null

function Redact([string]$s) {
    $s = $s -replace [regex]::Escape($env:USERPROFILE), '<USERPROFILE>'
    $s = $s -replace [regex]::Escape(($env:USERPROFILE -replace '\\','/')), '<USERPROFILE>'
    if ($env:USERNAME) {
        $s = $s -replace ('(?i)' + [regex]::Escape("$env:USERDOMAIN\$env:USERNAME")), '<USER>'
        $s = $s -replace ('(?i)\b' + [regex]::Escape($env:USERNAME) + '\b'), '<USER>'
    }
    $s = $s -replace 'S-1-5-21-[0-9-]+', '<SID>'
    $s = $s -replace '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}', '<EMAIL>'
    return $s
}
function Cap([string]$name, [string[]]$cmds) {
    $lines = New-Object System.Collections.Generic.List[string]
    $lines.Add("# captured $(Get-Date -Format s) on Windows host, PowerShell $($PSVersionTable.PSVersion), HEAD $(git rev-parse --short=9 HEAD)")
    foreach ($c in $cmds) {
        $lines.Add("PS> $c")
        $global:LASTEXITCODE = 0
        $o = & ([scriptblock]::Create($c)) *>&1 | ForEach-Object { "$_" }
        $code = $LASTEXITCODE
        foreach ($l in $o) { $lines.Add($l) }
        $lines.Add("[exit $code]")
        $lines.Add('')
    }
    $text = Redact ($lines -join "`n")
    Set-Content -LiteralPath (Join-Path $Out "$name.console.txt") -Value $text -Encoding utf8NoBOM
}
function SnapId([string]$dir) { $j = (Snap $dir) -join "|"; $sha = [System.Security.Cryptography.SHA256]::Create(); ([BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($j))) -replace "-","").Substring(0,16) }
function Snap([string]$dir) {
    Get-ChildItem -LiteralPath $dir -File | Sort-Object Name | ForEach-Object {
        "{0} {1} {2}" -f $_.Name, $_.Length, (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.Substring(0,16) }
}

if ($Phase -in 'build','all') {
  # vcpkg: classic mode. The repo root carries vcpkg.json (manifest mode), where
  # `vcpkg install <port>` is refused, so it runs from TEMP. The standalone
  # binding has no manifest, so its configure reads VCPKG_ROOT\installed.
  Cap 'vcpkg_pybind11' @(
    'Push-Location $env:TEMP; & (Join-Path $env:VCPKG_ROOT "vcpkg.exe") install pybind11:x64-windows 2>&1 | Select-Object -Last 15; $e=$LASTEXITCODE; Pop-Location; $global:LASTEXITCODE=$e',
    'Push-Location $env:TEMP; & (Join-Path $env:VCPKG_ROOT "vcpkg.exe") list pybind11; & (Join-Path $env:VCPKG_ROOT "vcpkg.exe") list lmdb; Pop-Location',
    'Get-Item (Join-Path $env:VCPKG_ROOT "installed\x64-windows\share\pybind11\pybind11Config.cmake") | ForEach-Object { "{0} {1}" -f $_.FullName, $_.LastWriteTime.ToString("s") }'
  )

  $pre = @{
    status = (git --no-optional-locks status --porcelain -uall) -join "`n"
    caches = (Get-ChildItem build\CMakeCache.txt, build-wsl-lean\CMakeCache.txt | ForEach-Object { "$($_.FullName) $($_.LastWriteTime.ToString('o'))" }) -join "`n"
  }
  Cap 'build_pydottalk' @(
    'git check-ignore -v build-pydottalk/CMakeCache.txt build-pydottalk/python/pydottalk.cp312-win_amd64.pyd',
    'Test-Path build-pydottalk',
    '.\build_pydottalk.ps1 2>&1 | ForEach-Object { "$_" }'
  )
  $postStatus = (git --no-optional-locks status --porcelain -uall) -join "`n"
  $postCaches = (Get-ChildItem build\CMakeCache.txt, build-wsl-lean\CMakeCache.txt | ForEach-Object { "$($_.FullName) $($_.LastWriteTime.ToString('o'))" }) -join "`n"
  $verdict = @(
    "git status (-uall, tracked+untracked-not-ignored) unchanged by build: $($pre.status -eq $postStatus)",
    "main-tree CMake caches unchanged by build: $($pre.caches -eq $postCaches)"
  )
  if ($pre.status -ne $postStatus) { $verdict += 'DIFF:'; $verdict += (Compare-Object ($pre.status -split "`n") ($postStatus -split "`n") | ForEach-Object { "$($_.SideIndicator) $($_.InputObject)" }) }
  Cap 'build_pydottalk_footprint' @(
    ('"' + (($verdict | ForEach-Object { $_ -replace '"','''' }) -join '","') + '"'),
    'Get-ChildItem build-pydottalk\python | ForEach-Object { "{0} {1} {2}" -f $_.Name, $_.Length, $_.LastWriteTime.ToString("s") }',
    'Get-FileHash build-pydottalk\python\pydottalk*.pyd -Algorithm SHA256 | ForEach-Object { $_.Hash }',
    'Select-String -Path build-pydottalk\CMakeCache.txt -Pattern "^DOTTALK_INDEX_MODE:|^Python3_EXECUTABLE:|^CMAKE_GENERATOR:|^pybind11_DIR:|^CMAKE_TOOLCHAIN_FILE:" | ForEach-Object { $_.Line }',
    '& (Get-ChildItem "$env:ProgramFiles\Microsoft Visual Studio\2022\*\VC\Tools\MSVC\*\bin\Hostx64\x64\dumpbin.exe" | Select-Object -First 1).FullName /dependents (Get-ChildItem build-pydottalk\python\pydottalk*.pyd).FullName | Select-String -Pattern "\.dll" | ForEach-Object { $_.Line.Trim() }'
  )
}

if ($Phase -in 'run','all') {
  # pydottalk_smoke_readonly opens the (gitignored, local-only) sandbox table in place
  $sb = SnapId dottalkpp\data\dbf\sandbox
  Cap 'ctest_pydottalk' @(
    'ctest --test-dir build-pydottalk -C Release -N',
    'ctest --test-dir build-pydottalk -C Release -L pydottalk --output-on-failure',
    "'dbf/sandbox directory unchanged by ctest (names, sizes, sha256): ' + ((SnapId dottalkpp\data\dbf\sandbox) -eq '$sb')"
  )
  Cap 'import_runtime' @(
    "& `$py12 -I $probe --module-dir build-pydottalk\python import"
  )
  Cap 'api_runtime' @(
    "& `$py12 -I $probe --module-dir build-pydottalk\python api"
  )

  # read. PRIVACY + CLEAN-CLONE RULE: the tables are read from the COMMITTED
  # blobs (git show HEAD:<path>) into a scratch dir, never from a working copy,
  # which may carry local edits (measured 2026-12-06: dbf/x32/STUDENTS.dbf did).
  function BlobTo([string]$rel, [string]$dest) {
    cmd /c "git show HEAD:$rel > `"$dest`""
    if ($LASTEXITCODE -ne 0) { throw "git show HEAD:$rel failed" }
  }
  $scratch = Join-Path $env:TEMP 'dev41_read_scratch'
  Remove-Item -LiteralPath $scratch -Recurse -Force -ErrorAction SilentlyContinue
  New-Item -ItemType Directory -Path "$scratch\x32", "$scratch\x64", "$scratch\x64_nosidecar" | Out-Null
  BlobTo 'dottalkpp/data/dbf/x32/STUDENTS.dbf' "$scratch\x32\STUDENTS.dbf"
  BlobTo 'dottalkpp/data/dbf/x64/STUDENTS.dbf' "$scratch\x64\STUDENTS.dbf"
  BlobTo 'dottalkpp/data/dbf/x64/STUDENTS.dtx' "$scratch\x64\STUDENTS.dtx"
  BlobTo 'dottalkpp/data/dbf/x64/STUDENTS.dbf' "$scratch\x64_nosidecar\STUDENTS.dbf"

  # 1. the .dtx auto-create (OI-062): x64 table WITHOUT its sidecar
  Cap 'read_scratch_copy_nosidecar' @(
    "Get-ChildItem '$scratch\x64_nosidecar' -File | ForEach-Object { 'before: ' + `$_.Name + ' ' + `$_.Length }",
    "& `$py12 -I $probe --module-dir build-pydottalk\python read '$scratch\x64_nosidecar\STUDENTS.dbf' | Select-Object -First 6",
    "Get-ChildItem '$scratch\x64_nosidecar' -File | ForEach-Object { 'after : ' + `$_.Name + ' ' + `$_.Length }"
  )

  # 2. committed blobs, sidecar present: the read path, and proof the open writes nothing
  $b32 = Snap "$scratch\x32"; $b64 = Snap "$scratch\x64"
  Cap 'read_scratch_copy' @(
    "git rev-parse HEAD:dottalkpp/data/dbf/x32/STUDENTS.dbf HEAD:dottalkpp/data/dbf/x64/STUDENTS.dbf HEAD:dottalkpp/data/dbf/x64/STUDENTS.dtx  # the blobs read below",
    "& `$py12 -I $probe --module-dir build-pydottalk\python read '$scratch\x32\STUDENTS.dbf' '$scratch\x64\STUDENTS.dbf'",
    "'scratch x32 unchanged by open: ' + ((`$(Snap '$scratch\x32') -join '|') -eq '$($b32 -join '|')'); 'scratch x64 unchanged by open: ' + ((`$(Snap '$scratch\x64') -join '|') -eq '$($b64 -join '|')')"
  )
  $scratchClean = ((Snap "$scratch\x64") -join '|') -eq ($b64 -join '|')
  Remove-Item -LiteralPath $scratch -Recurse -Force -ErrorAction SilentlyContinue

  # 3. one tracked table in place, to prove an open leaves the tracked directory
  #    byte-identical. x64 only, and only when its working copy equals HEAD; the
  #    x32 working copy is never opened or hashed.
  $x64Clean = -not (git --no-optional-locks status --porcelain -- dottalkpp/data/dbf/x64)
  if ($scratchClean -and $x64Clean) {
    $t64 = SnapId dottalkpp\data\dbf\x64
    Cap 'read_tracked_tables' @(
      'git --no-optional-locks status --porcelain -- dottalkpp/data/dbf/x64; "(empty above = dbf/x64 working copy equals HEAD)"',
      "& `$py12 -I $probe --module-dir build-pydottalk\python read dottalkpp/data/dbf/x64/STUDENTS.dbf",
      "'dbf/x64 directory unchanged by the open (names, sizes, sha256): ' + ((SnapId dottalkpp\data\dbf\x64) -eq '$t64')"
    )
  } else {
    Set-Content -LiteralPath (Join-Path $Out 'read_tracked_tables.console.txt') -Value "# NOT RUN: scratchClean=$scratchClean x64WorkingCopyEqualsHead=$x64Clean. The tracked table is opened only when both hold." -Encoding utf8NoBOM
  }


  Cap 'namespace_false_pass_RED' @(
    'Test-Path bindings/pydottalk/__init__.py',
    "& `$py12 -I $probe --module-dir bindings namespace",
    'Remove-Item Env:PYDOTTALK_BIN -ErrorAction SilentlyContinue; & $py12 bindings/pydottalk_probe_api.py; "probe_api exit code with NO module on its path: $LASTEXITCODE"'
  )
}
