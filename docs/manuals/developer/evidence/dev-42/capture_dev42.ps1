# dev-42 SQLsel internals -- evidence capture (read-only against the tree).
#
# Every engine run happens in a THROWAWAY runtime root under %TEMP%: the built
# exe and its DLLs are copied to <root>\bin and a subset of the shipped data
# (no pinocchio, no lmdb, no biblebase) to <root>\data. The CLI resolves its
# data root from the working directory, so INIT: Paths names the temp root and
# no SANDBOX fixture, regression log, workspace catalog backup or .dtx sidecar
# (OI-062) lands in dottalkpp\data. The two ctests are run by hand for the same
# reason: under ctest the seam test's WORK is the build tree.
#
# Usage (PowerShell 7 x64, from anywhere):
#   pwsh -NoProfile -File D:\code\ccode\docs\manuals\developer\evidence\dev-42\capture_dev42.ps1
#
# Output: one *.console.txt per run beside this script, each starting with the
# exact command. <USERPROFILE> is redacted.

$ErrorActionPreference = 'Stop'
$Repo = (git -C $PSScriptRoot rev-parse --show-toplevel).Trim() -replace '/', '\'
$Ev   = $PSScriptRoot
$RT   = Join-Path $env:TEMP 'dev42_sqlsel_rt'
$Exe  = Join-Path $Repo 'build\src\Release\dottalkpp.exe'
$py12 = Join-Path $Repo '.venv312\Scripts\python.exe'

function Redact([string]$s) {
    $s = $s.Replace($env:USERPROFILE, '<USERPROFILE>')
    return $s.Replace(($env:USERPROFILE -replace '\\', '/'), '<USERPROFILE>')
}
function Save([string]$name, [string]$command, [object[]]$lines) {
    $body = @("# command: $command", "# captured: $((Get-Date).ToString('s')) on $([Environment]::OSVersion.VersionString), PowerShell $($PSVersionTable.PSVersion)", '') + ($lines | ForEach-Object { "$_" })
    Set-Content -Path (Join-Path $Ev $name) -Value (Redact ($body -join "`n")) -Encoding utf8NoBOM
}

# --- the throwaway runtime root ------------------------------------------
if (Test-Path $RT) { Remove-Item $RT -Recurse -Force }
New-Item -ItemType Directory -Force "$RT\bin", "$RT\data" | Out-Null
Copy-Item "$Repo\dottalkpp\bin\*.dll" "$RT\bin\"
Copy-Item "$Repo\dottalkpp\bin\*.ini" "$RT\bin\"
Copy-Item $Exe "$RT\bin\"
foreach ($d in 'scripts','help','sys','workspaces','schemas','tests','metadata_x64','locale','meta') {
    if (Test-Path "$Repo\dottalkpp\data\$d") { Copy-Item "$Repo\dottalkpp\data\$d" "$RT\data\$d" -Recurse }
}
foreach ($d in 'dbf','indexes','lmdb','logs','tmp','projects','sandbox') { New-Item -ItemType Directory -Force "$RT\data\$d" | Out-Null }
Get-ChildItem "$Repo\dottalkpp\data\dbf" -Directory | Where-Object Name -ne 'pinocchio' |
    ForEach-Object { Copy-Item $_.FullName "$RT\data\dbf\$($_.Name)" -Recurse }
Get-ChildItem "$Repo\dottalkpp\data\dbf" -File | Copy-Item -Destination "$RT\data\dbf\"
# SQLSEL_CASCADE (AIF-169) reads the Cascade ERP bundle: its x64 DBFs and the
# sealed SQLite carrier. Its 4.3 GB LMDB folder is left out (created empty);
# the spec's SQLITE OPEN is READWRITE|CREATE, one more reason to run on a copy.
$cas = "$Repo\dottalkpp\data\systems\cascade_erp"
New-Item -ItemType Directory -Force "$RT\data\systems\cascade_erp\lmdb" | Out-Null
foreach ($d in 'dbf','indexes','meta','schema','scripts','sqlite') {
    if (Test-Path "$cas\$d") { Copy-Item "$cas\$d" "$RT\data\systems\cascade_erp\$d" -Recurse }
}

$env:X64BASE_SQLSEL_RESULT_TRACE = '0'
function Run-Dts([string]$name, [string[]]$dts) {
    $file = Join-Path $RT "$($name).dts"
    Set-Content -Path $file -Value ($dts -join "`n") -Encoding ascii
    Push-Location "$RT\data"
    try {
        $sw = [Diagnostics.Stopwatch]::StartNew()
        $out = & "$RT\bin\dottalkpp.exe" --script $file 2>&1
        $code = $LASTEXITCODE
        $sw.Stop()
    } finally { Pop-Location }
    $cmd = "cd $RT\data; `$env:X64BASE_SQLSEL_RESULT_TRACE='0'; $RT\bin\dottalkpp.exe --script $file"
    Save "$name.console.txt" $cmd (@('# script:') + ($dts | ForEach-Object { "#   $_" }) + @('') + $out + @('', "# exit=$code elapsed=$([int]$sw.Elapsed.TotalSeconds)s"))
}

# --- 1. HEAD, exe currency -------------------------------------------------
Push-Location $Repo
$core = (Select-String cmake/X64baseSqlselCore.cmake -Pattern '^\s+(src/\S+)' | ForEach-Object { $_.Matches[0].Groups[1].Value }) +
        @('src/cli/cmd_sql_select.cpp','src/cli/sqlsel_statement.hpp','src/cli/sqlsel_statement_cli.cpp','src/sqlsel','include/sqlsel','src/cli/sqlsel_context_regression.cpp')
$lines = @()
$lines += "HEAD:               $(git rev-parse HEAD) $(git rev-parse --abbrev-ref HEAD)"
$lines += "origin/development: $(git rev-parse origin/development)"
$lines += "exe:                $Exe  LastWriteTime=$((Get-Item $Exe).LastWriteTime.ToString('s'))"
$lines += "exe in temp root:   $RT\bin\dottalkpp.exe"
$lines += "last commit touching the SQL core ($($core.Count) paths): $(git log -1 --format='%h %ci' -- $core)"
$lines += "core diff from the exe's stamped commit ffc7c63c to HEAD (empty = none):"
$lines += (git diff --stat ffc7c63c HEAD -- $core)
$lines += "working-tree modifications on the core (empty = none):"
$lines += (git --no-optional-locks status --porcelain -- $core)
Pop-Location
Save 'exe_currency.console.txt' 'git rev-parse / git log -1 -- <core> / git diff --stat ffc7c63c HEAD -- <core> / git status --porcelain -- <core>' $lines
Run-Dts 'exe_banner_and_paths' @('VERSION','SQLVER','INIT PATHS')

# --- 2. SQLsel regressions (all in the temp root) ---------------------------
$specs = 'SQLMODE_SMOKE','SQLSEL_BUFFER_VIS','SQLSEL_SELECT_V1','SQLSEL_INNER_JOIN','SQLSEL_JOIN_EDGES',
         'SQLSEL_LEFT_JOIN','SQLSEL_JOIN_FAMILY','SQLSEL_SET_OPS','SQLSEL_AGGREGATES','SQLSEL_CASCADE',
         'SQLSEL_NULL_CASE','SQLSEL_STORED_NULL','SQLSEL_DML_NULL','SQLSEL_DATE_ARITH','SQLSEL_SUBQUERIES',
         'SQLSEL_ADVANCED_JOIN','SQLSEL_DML','SQLSEL_WORKSPACE','SQLSEL_PARALLEL'
foreach ($s in $specs) { Run-Dts "regression_$s" @("REGRESSION RUN $s") }
Run-Dts 'regression_SQLCONTEXT' @('REGRESSION SQLCONTEXT')

# The Cascade battery projects fictional employee names (tracked ERP sample
# data). This folder carries no personal names, so every word in a person-name
# column (First_Name, Last_Name, FULL_NAME, First_Name || ' ' || Last_Name) is
# replaced by <NAME> throughout the capture. The PASS verdict is the engine's,
# computed before redaction; nothing else in the file is altered.
function Redact-PersonNames([string]$path) {
    $lines = Get-Content $path
    $names = [Collections.Generic.HashSet[string]]::new()
    $cols = $null
    foreach ($ln in $lines) {
        if ($ln -notmatch '\|') { $cols = $null; continue }
        $cells = [regex]::Split($ln, '(?<!\|)\|(?!\|)')
        if ($ln -match '(?i)first_name|last_name|full_name') {
            $cols = @(0..($cells.Count - 1) | Where-Object { $cells[$_] -match '(?i)first_name|last_name|full_name' })
            continue
        }
        if ($cols -and $ln -notmatch '^-+\+') {
            foreach ($c in $cols) { if ($c -lt $cells.Count) { $cells[$c].Trim() -split '\s+' | Where-Object { $_ } | ForEach-Object { [void]$names.Add($_) } } }
        }
    }
    $text = $lines -join "`n"
    foreach ($n in $names) { $text = [regex]::Replace($text, "\b$([regex]::Escape($n))\b", '<NAME>') }
    $text = $text -replace '(?m)^(# captured: .*)$', "`$1`n# redaction: $($names.Count) distinct word(s) from person-name result columns replaced by <NAME>"
    Set-Content -Path $path -Value $text -Encoding utf8NoBOM
}
Redact-PersonNames (Join-Path $Ev 'regression_SQLSEL_CASCADE.console.txt')

# --- 3. ctests, run by hand so WORK is temp --------------------------------
$work = Join-Path $env:TEMP 'dev42_seam_work'
$out = & cmake "-DDOTTALKPP=$Exe" "-DWORK=$work" -P "$Repo\src\tests\sqlsel_statement_result_seam_test.cmake" 2>&1
Save 'ctest_sqlsel_statement_result_seam.console.txt' "cmake -DDOTTALKPP=$Exe -DWORK=$work -P $Repo\src\tests\sqlsel_statement_result_seam_test.cmake" ($out + @('', "# exit=$LASTEXITCODE"))
$odbc = "$Repo\build\odbc-check\Release\odbc_sqlsel_test.exe"
$out = & $odbc 2>&1
Save 'ctest_odbc_standalone_sqlsel.console.txt' "$odbc   (exe LastWriteTime=$((Get-Item $odbc).LastWriteTime.ToString('s')); fixtures under %TEMP%\sqlsel-native-*)" ($out + @('', "# exit=$LASTEXITCODE"))

# --- 4. read-only SELECT transcript over shipped sample data ---------------
# Projects keys, codes and numbers only: the sample tables carry synthetic
# names and e-mail addresses, which stay out of this folder.
Run-Dts 'select_transcript' @(
  'SET ECHO ON','STOP_ON_ERROR OFF','CLOSE ALL',
  'SELECT 1','USE dbf\x64\STUDENTS','SELECT 2','USE dbf\x64\ENROLL','SELECT 3','USE dbf\x64\MAJORS','SELECT 1',
  '? RECNO()',
  'SQLSEL SID,MAJOR,GPA FROM STUDENTS WHERE GPA >= 3.9 ORDER BY GPA DESC LIMIT 5',
  'SQLSEL COUNT(*) FROM STUDENTS WHERE MAJOR = "CSCI"',
  'SQLSEL S.SID,S.MAJOR,E.CLS_ID,E.GRADE FROM STUDENTS S JOIN ENROLL E ON S.SID = E.SID WHERE S.SID = 50000000',
  'SQLSEL MAJOR,COUNT(*) AS N,AVG(GPA) AS AVG_GPA FROM STUDENTS GROUP BY MAJOR ORDER BY MAJOR',
  'SQLSEL M.MAJOR,S.SID FROM MAJORS M LEFT JOIN STUDENTS S ON M.MAJOR = S.MAJOR WHERE S.SID IS NULL',
  # The sample data matches fully, so produced absence is forced with a key
  # that never matches (SID 5000xxxx vs ENR_ID 1..686): IS NULL is TRUE on the
  # <UNMATCHED> cells, = NULL is UNKNOWN and keeps nothing.
  'SQLSEL S.SID,E.ENR_ID FROM STUDENTS S LEFT JOIN ENROLL E ON S.SID = E.ENR_ID WHERE E.ENR_ID IS NULL LIMIT 3',
  'SQLSEL COUNT(*) FROM STUDENTS S LEFT JOIN ENROLL E ON S.SID = E.ENR_ID WHERE E.ENR_ID IS NULL',
  'SQLSEL COUNT(*) FROM STUDENTS S LEFT JOIN ENROLL E ON S.SID = E.ENR_ID WHERE E.ENR_ID = NULL',
  'SQLSEL COUNT(*) FROM STUDENTS WHERE GPA = NULL',
  'SQLSEL COUNT(*) FROM STUDENTS WHERE MAJOR IS NULL',
  # user manual sqlsel.md:299 says SUM(SALARY+1) is refused; source accepts
  # "one column or expression" (parse_aggregate_item). Measure it.
  'SQLSEL SUM(GPA+1) AS S1,SUM(GPA) AS S0,COUNT(*) AS N FROM STUDENTS',
  # NULLS FIRST|LAST (parse_order_modifiers) is absent from the user manual.
  'SQLSEL SID,GPA FROM STUDENTS ORDER BY GPA ASC NULLS LAST LIMIT 2',
  'SQLSEL SID FROM STUDENTS UNION SELECT SID FROM ENROLL ORDER BY SID',
  'SQLSEL SUM(*) FROM STUDENTS',
  'SQLSEL DELETE FROM STUDENTS',
  '? RECNO()',
  'CLOSE ALL')

# --- 5. anchor map at HEAD, from HEAD blobs --------------------------------
$head = Join-Path $env:TEMP 'dev42_headtree'
if (Test-Path $head) { Remove-Item $head -Recurse -Force }
New-Item -ItemType Directory -Force "$head\docs\manuals\anchors", "$head\tools\fullstack_docs" | Out-Null
Push-Location $Repo
foreach ($p in 'docs/manuals/anchors/manual_generation_anchor_map_v1.csv','DOTTALKPP_MANUAL_ANCHOR_MAP_V1.md','tools/fullstack_docs/derive_anchor_map.py') {
    # cmd redirection keeps the blob's bytes exactly (PowerShell would re-encode).
    cmd /c "git show HEAD:$p > `"$(Join-Path $head ($p -replace '/', '\'))`""
}
Pop-Location
Push-Location $head
$out = & $py12 .\tools\fullstack_docs\derive_anchor_map.py --engine . --check 2>&1
$code = $LASTEXITCODE
Pop-Location
Save 'anchor_map_sync_at_HEAD.console.txt' "cd $head; $py12 tools\fullstack_docs\derive_anchor_map.py --engine . --check   (CSV, MD and script extracted with git show HEAD:<path>)" ($out + @('', "# exit=$code"))

"done: $Ev"
