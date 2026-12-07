# Captures dev-41 (pydottalk, the Python bindings) evidence. READ-ONLY.
# Each .console.txt starts with the exact command(s). Nothing here builds,
# configures, pip-installs, stages, commits or writes outside this directory.
# The DBF header read opens the sample table 'rb' and closes it.
param([string]$Out = 'docs/manuals/developer/evidence/dev-41', [string]$Suffix = '')
$ErrorActionPreference = 'Continue'
Set-Location (git rev-parse --show-toplevel)
$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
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
    Set-Content -LiteralPath (Join-Path $Out "$name$Suffix.console.txt") -Value $text -Encoding utf8NoBOM
}

# --- 0. commit check ----------------------------------------------------------
Cap 'head_and_remote' @(
  'git rev-parse HEAD',
  'git rev-parse --abbrev-ref HEAD',
  'git rev-parse origin/development',
  'git ls-remote origin refs/heads/development'
)

# --- 1. inventory: tracked files, exact line counts, banner yes/no --------------
Cap 'inventory' @(
  'git ls-files | Where-Object { $_ -match "(?i)pydottalk|AddPydot" -and $_ -notmatch "^docs/(datadict|messaging)/" } | ForEach-Object { "{0,-70} {1,5}  banner={2}" -f $_, ([System.IO.File]::ReadAllLines((Join-Path $PWD $_))).Count, [bool](Select-String -LiteralPath $_ -Pattern "@dottalk.file" -Quiet) }',
  'git ls-files bindings/run_pydottalk_smokes.ps1; "tracked-count: " + @(git ls-files bindings/run_pydottalk_smokes.ps1).Count',
  'git check-ignore -v bindings/run_pydottalk_smokes.ps1; "check-ignore exit (1 = NOT ignored): $LASTEXITCODE"',
  'Get-Item bindings/run_pydottalk_smokes.ps1 | ForEach-Object { "{0} {1} B {2}" -f $_.Name, $_.Length, $_.LastWriteTime.ToString("s") }',
  'git grep -n "run_pydottalk_smokes.ps1" -- "*.ps1" "*.md" "*.yaml"',
  'git grep -n "src/bindings/pydottalk\|BUILD_PYDOT_TALK" -- "*.txt" "*.cmake" "*.json" "*.ps1"; "grep exit (1 = no build file names src/bindings/pydottalk.cpp): $LASTEXITCODE"',
  'Select-String -Path src/CMakeLists.txt -Pattern "src/bindings" | ForEach-Object { "src/CMakeLists.txt:" + $_.LineNumber + ": " + $_.Line.Trim() }',
  'git grep -n "pydottalk" -- pycrud/pydottalk_api/app; "grep exit (1 = the FastAPI app never imports pydottalk): $LASTEXITCODE"'
)

# --- 2. build status: is there a module, and could one be built -----------------
Cap 'module_build_status' @(
  'Get-ChildItem -Path . -Recurse -Include "pydottalk*.pyd","pydottalk*.so" -Depth 6 -ErrorAction SilentlyContinue | ForEach-Object { "{0} {1} {2}" -f $_.FullName, $_.Length, $_.LastWriteTime.ToString("s") }; "in-tree module count: " + @(Get-ChildItem -Path . -Recurse -Include "pydottalk*.pyd","pydottalk*.so" -Depth 6 -ErrorAction SilentlyContinue).Count',
  'foreach ($d in "build-pydottalk\python","build-labtalk\python","build\python","build\bindings\pydottalk") { "{0,-28} exists={1}" -f $d, (Test-Path $d) }',
  'Get-ChildItem -Directory -Filter "build*" | ForEach-Object { "{0,-26} {1}" -f $_.Name, $_.LastWriteTime.ToString("s") }',
  'Select-String -Path build\CMakeCache.txt,build-wsl-lean\CMakeCache.txt -Pattern "^BUILD_PYDOTTALK:|^DOTTALK_INDEX_MODE:|^CMAKE_GENERATOR:" | ForEach-Object { (Split-Path (Split-Path $_.Path) -Leaf) + ": " + $_.Line }',
  '. ./launch-common.ps1; $m = Resolve-DotTalkPyModuleDir -RepoRoot (Get-Location).Path; "Resolve-DotTalkPyModuleDir -> [" + $m + "]"',
  'git log -1 --format="last commit touching bindings/pydottalk src/xbase src/memo: %h %cI" -- bindings/pydottalk src/xbase src/memo',
  '& $py12 --version; & $py12 -c "import pybind11; print(pybind11.__version__)"',
  '"VCPKG_ROOT set: " + [bool]$env:VCPKG_ROOT; if ($env:VCPKG_ROOT) { "vcpkg toolchain exists: " + (Test-Path (Join-Path $env:VCPKG_ROOT "scripts\buildsystems\vcpkg.cmake")); "pybind11Config.cmake in VCPKG_ROOT\installed\x64-windows: " + (Test-Path (Join-Path $env:VCPKG_ROOT "installed\x64-windows\share\pybind11\pybind11Config.cmake")); "python3 tools dirs: " + ((Get-ChildItem (Join-Path $env:VCPKG_ROOT "installed\*\tools\python3\python.exe") -ErrorAction SilentlyContinue | ForEach-Object FullName) -join "; ") }',
  '@(Get-ChildItem -Recurse -Filter pybind11Config.cmake -Path build,build-wsl-lean -Depth 6 -ErrorAction SilentlyContinue).Count | ForEach-Object { "pybind11Config.cmake in build trees: $_" }',
  'Get-ChildItem D:\code -Recurse -Filter "pydottalk*.pyd" -Depth 8 -ErrorAction SilentlyContinue | Where-Object { $_.FullName -notlike "D:\code\ccode\*" } | ForEach-Object { "OUTSIDE TREE (not HEAD, not usable as evidence): {0} {1} {2}" -f $_.FullName, $_.Length, $_.LastWriteTime.ToString("s") }'
)

# --- 3. import smoke: what a user gets today ------------------------------------
Cap 'import_smoke' @(
  '$env:PYTHONPATH = (Join-Path (Get-Location).Path "build-pydottalk\python"); & $py12 -c "import sys; print(sys.version.split()[0]); import pydottalk; print(pydottalk.version())"; Remove-Item Env:PYTHONPATH',
  '& $py12 -c "import importlib.util; print(''find_spec(pydottalk) ->'', importlib.util.find_spec(''pydottalk''))"',
  '# the smokes put bindings/ on sys.path; bindings/pydottalk/ has no __init__.py, so with no .pyd built it imports as an EMPTY NAMESPACE PACKAGE',
  '& $py12 -c "import sys; sys.path.insert(0, ''bindings''); import pydottalk; print(''imported:'', pydottalk); print(''__file__:'', getattr(pydottalk, ''__file__'', None)); print(''__path__:'', list(pydottalk.__path__)); print(''has version():'', hasattr(pydottalk, ''version''))"',
  'Test-Path bindings/pydottalk/__init__.py',
  'pwsh -NoProfile -File ./pydottalk.ps1'
)

# --- 4. the package's own tests, as they stand (all need the module) -------------
Cap 'package_tests' @(
  '& $py12 bindings/pydottalk/src/test_table.py',
  '& $py12 bindings/pydottalk_smoke_readonly.py',
  '& $py12 bindings/pydottalk_probe_api.py',
  'pwsh -NoProfile -File ./run-pydottalk.ps1',
  'Get-ChildItem dottalkpp/data/dbf/sandbox -Filter "PYDT_*" | ForEach-Object { "{0} {1} {2} tracked={3}" -f $_.Name, $_.Length, $_.LastWriteTime.ToString("s"), [bool](git ls-files $_.FullName) }'
)

# --- 5. API listing: static, from source at HEAD (dir() needs the module) --------
Cap 'api_listing_static' @(
  'Select-String -Path bindings/pydottalk/src/module.cpp -Pattern "PYBIND11_MODULE|m\.def\(|m\.attr\(|def_submodule|py::enum_|py::class_|\.value\(|\.def\(" | ForEach-Object { "module.cpp:" + $_.LineNumber + ": " + $_.Line.Trim() }',
  'Select-String -Path bindings/pydottalk/src/module.cpp -Pattern "return .pydottalk " | ForEach-Object { "module.cpp:" + $_.LineNumber + ": " + $_.Line.Trim() }',
  'Select-String -Path bindings/PYDOTTALK_STARTER_README.md -Pattern "pydottalk 0\." | ForEach-Object { "PYDOTTALK_STARTER_README.md:" + $_.LineNumber + ": " + $_.Line.Trim() }',
  'Select-String -Path bindings/pydottalk/src/table.py,bindings/pydottalk_helpers.py -Pattern "^class |^    def [a-z]" | ForEach-Object { (Split-Path $_.Path -Leaf) + ":" + $_.LineNumber + ": " + $_.Line.Trim() }'
)

# --- 6. expected answers for the sample table, read from the DBF header ---------
# Pure-Python header read (no engine, no module): the baseline the import smoke
# must reproduce once a module exists.
$hdr = @'
import struct, sys
p = sys.argv[1]
with open(p, "rb") as f:
    h = f.read(32)
    ver, yy, mm, dd, nrec, hlen, rlen = struct.unpack("<BBBBIHH", h[:12])
    print("file        :", p)
    print("version byte: 0x%02X" % ver)
    print("records     :", nrec, " header_len:", hlen, " rec_len:", rlen)
    fields = []
    while True:
        d = f.read(32)
        if not d or d[0] == 0x0D:
            break
        fields.append((d[:11].split(b"\0")[0], d[11:12], d[16], d[17]))
    print("field descriptors before 0x0D:", len(fields))
    # ascii() so a non-dBase descriptor layout shows as bytes instead of crashing
    for n, t, l, dec in fields:
        print("  %-24s %-6s %3d %d" % (ascii(n), ascii(t), l, dec))
    if ver != 0x03:
        print("NOTE: version byte is not 0x03; the 32-byte dBase descriptor reading above may not apply to this layout")
'@
$hdrPath = Join-Path $env:TEMP 'dev41_dbf_header.py'
Set-Content -LiteralPath $hdrPath -Value $hdr -Encoding utf8NoBOM
Cap 'sample_table_expected' @(
  'git check-ignore -v dottalkpp/data/dbf/sandbox/students.dbf  # the smokes'' default data dir is gitignored: not in a clean clone',
  "& `$py12 -I '$hdrPath' dottalkpp/data/dbf/sandbox/students.dbf",
  "& `$py12 -I '$hdrPath' dottalkpp/data/dbf/sandbox/students_x64.dbf",
  'git ls-files | Select-String -Pattern "(?i)students[^/]*\.dbf$" | ForEach-Object { "tracked: " + $_ }',
  # the tracked tables are read from the COMMITTED blob, never the working copy
  "cmd /c `"git show HEAD:dottalkpp/data/dbf/x32/STUDENTS.dbf > `$env:TEMP\dev41_hdr_x32.dbf`"; & `$py12 -I '$hdrPath' `"`$env:TEMP\dev41_hdr_x32.dbf`"; Remove-Item `"`$env:TEMP\dev41_hdr_x32.dbf`"",
  "cmd /c `"git show HEAD:dottalkpp/data/dbf/x64/STUDENTS.dbf > `$env:TEMP\dev41_hdr_x64.dbf`"; & `$py12 -I '$hdrPath' `"`$env:TEMP\dev41_hdr_x64.dbf`"; Remove-Item `"`$env:TEMP\dev41_hdr_x64.dbf`""
)
Remove-Item -LiteralPath $hdrPath -ErrorAction SilentlyContinue

# --- 7. docs and anchor ----------------------------------------------------------
Cap 'docs_and_anchor' @(
  'Select-String -Path docs/manuals/anchors/manual_generation_anchor_map_v1.csv -Pattern "^anchor_id|ANCHOR-PYTHON-BINDINGS" | ForEach-Object { $_.Line }',
  'git grep -n -i "pydottalk" -- BUILDING.md AI_README.md coordination/OPEN_ITEMS.md docs/manuals/developer/dev labtalk/registries/projects.yaml docs/contracts/CONTRACT_REGISTRY_V1.md | ForEach-Object { if ($_.Length -gt 240) { $_.Substring(0,240) + " ..." } else { $_ } }',
  'Select-String -Path bindings/pydottalk/src/module.cpp,bindings/pydottalk/CMakeLists.txt,build_pydottalk.ps1 -Pattern "^(//|#) lane:" | ForEach-Object { (Split-Path $_.Path -Leaf) + ":" + $_.LineNumber + ": " + $_.Line.Trim() }',
  'Select-String -Path docs/ai-friendly/AI_INTERACTION_INTAKE_QUEUE_V1.md -Pattern "^\| AIF-11[89] " | ForEach-Object { $_.Line.Substring(0, [Math]::Min(200, $_.Line.Length)) + " ..." }',
  'Select-String -Path CMakeLists.txt -Pattern "bindings/pydottalk/CMakeLists.txt:\d+" | ForEach-Object { "CMakeLists.txt:" + $_.LineNumber + ": " + $_.Line.Trim() }; Select-String -Path bindings/pydottalk/CMakeLists.txt -Pattern "^set\(CMAKE_POSITION_INDEPENDENT_CODE ON\)|^pybind11_add_module" | ForEach-Object { "bindings/pydottalk/CMakeLists.txt:" + $_.LineNumber + ": " + $_.Line.Trim() }',
  'Get-ChildItem docs/manuals/user -File | ForEach-Object Name; Get-ChildItem docs/manuals/developer/dev -File | Where-Object Name -match "dev-4" | ForEach-Object Name'
)
