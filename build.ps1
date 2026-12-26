# @dottalk.file v1
# subsystem: build
# layer: launcher
# owns: the house Windows build of the root tree with inline -D options (no preset)
# project: project.x64base.runtime
# lane: AIF-120
# owner: member.derald
# status: candidate
# entry: .\build.ps1 -Config Release
# invoked_by: manual
Param(
  [ValidateSet('Debug','Release')][string]$Config = 'Release',
  [switch]$UseNinja,
  [string]$BuildDir = '',
  [string]$VcpkgRoot = $env:VCPKG_ROOT,
  [string]$VcpkgTriplet = 'x64-windows',
  [string]$PythonExe = '',
  [switch]$NoIndex,
  [switch]$NoTV,
  [switch]$NoGui,
  [switch]$WithGui,
  [switch]$WithWx,
  [switch]$NoWorkbench,
  [switch]$WithPyDotTalk,
  [switch]$NoTests,
  # What to build beside the programs (owner, 2026-12-24: "we don't have to/want to build
  # EVERYTHING each time we update a prg"). Default: dottalkpp and the two servers.
  [switch]$WithWorkbench,
  [switch]$WithTests,
  [switch]$All,          # -WithWorkbench -WithTests
  # Build ONLY these CMake targets: .\build.ps1 -Target dottalkpp,uidef_form_test
  # (owner, 2026-12-25: use --target whenever possible). Rule: BUILDING.md, "Build only
  # what you need".
  [string[]]$Target = @(),
  [switch]$NoConch,      # do not check or take the build conch
  [switch]$ConchChecked  # internal: this is the build itself, run under the conch
)

$ErrorActionPreference = 'Stop'

# AIF-078, 2026-08-24 (steward: "-WithGui should be the default").
#
# The GUI used to be OFF unless asked for, and src/CMakeLists.txt:476 gates
# gui/core behind DOTTALK_WITH_GUI -- so a plain build did not COMPILE
# src/gui/core at all. Measured on 508325324: a build.ps1 run reported
# "Built OK" while session.obj was a full DAY older than dottalkpp.exe.
# Because the gate is at CONFIGURE time, even `cmake --build build` over the
# whole tree walked past it: 25 targets built, none of them the file that had
# just changed.
#
# The cost was not a slow build, it was SILENCE. ctest went 18 -> 20 the
# moment the GUI was switched on, and the two that appeared --
# dottalk_gui_core_async_smoke and dottalkpp_gui_match_count_test -- had not
# been failing. They had not been RUNNING, and nothing in a green summary
# said so. That is the same shape as REGRESSION ALL passing ten specs over a
# commit that rewrote the allocator without once exercising it.
#
# So the GUI now follows the house idiom for a feature that is ON: an opt-OUT
# switch, like -NoIndex and -NoTV. -WithGui is still ACCEPTED and still forces
# it on -- it is redundant now rather than wrong, and removing it would break
# every script and habit that spells it. -NoWx is NOT added: wxWidgets is a
# heavier dependency and DOTTALK_WITH_WX stays opt-in.
$GuiEnabled = (-not $NoGui) -or $WithGui

# THE HOUSE GUI, 2026-12-15 (owner: "I accept the recommendation to make
# arctictalk workbench our house gui"; "freeze app_gui as alpha/exp").
#
# The generated ArcticTalk Workbench (gui/uidef, launched by WORKBENCH) is now
# built with the CLI by default, through the root option
# DOTTALK_BUILD_UIDEF_WORKBENCH, and staged into dottalkpp\bin with a commit
# stamp (DOTTALK_STAGE_WORKBENCH). It used to be built only by
# gui\uidef\build_workbench.py into its own tree, so the copy a user ran was
# whatever that script last produced.
#
# Cost, measured in the configure graph (Linux/Ninja, 2026-12-15): the CLI alone
# is 550 compiles; CLI + Workbench was 1045, because the Workbench compiled every
# CLI source a second time. cmake/AddUidefWorkbench.cmake now gives dottalkpp the
# SAME objects, so CLI + Workbench is 561. The one-time cost is vcpkg installing
# wxWidgets (the 'wx' feature) into this build tree.
#
# -NoWorkbench opts out. -WithPyDotTalk (its own build-labtalk tree) leaves it
# out unless asked, for the same reason it leaves out the frozen wx GUI.
# -WithWx still builds the FROZEN dottalk_wb that APPGUI launches; opt-in.
$WbEnabled = (-not $NoWorkbench) -and (-not $WithPyDotTalk)
$RepoRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $RepoRoot

if ([string]::IsNullOrWhiteSpace($BuildDir)) {
  if ($WithPyDotTalk) {
    $BuildDir = Join-Path $RepoRoot 'build-labtalk'
  } else {
    $BuildDir = Join-Path $RepoRoot 'build'
  }
}

# `pwsh -File build.ps1 -Target a,b` arrives as ONE string, so split on commas here.
$Target = @($Target | ForEach-Object { "$_" -split ',' } | ForEach-Object { $_.Trim() } |
            Where-Object { $_ } | Select-Object -Unique)
if ($PSBoundParameters.ContainsKey('Target')) {
  if ($Target.Count -eq 0) { throw '-Target needs at least one CMake target name.' }
  if ($All -or $WithTests -or $WithWorkbench) {
    throw ('-Target builds only the targets you name, so it does not go with -All, -WithTests ' +
           'or -WithWorkbench. Add the names to -Target instead (the Workbench is arctictalk_workbench).')
  }
}

# THE BUILD CONCH, 2026-12-24 (owner: "it should still look to see if the conch is
# available and warn me/error me"). First, before the cache check below can delete
# anything: stop if somebody else is building in this folder, else hold build:ccode for
# the whole build. The build itself is this script run again, so that Ctrl-C and every
# throw below still give the conch back. Rules: tools/git/BuildConch.psm1.
if (-not $ConchChecked -and -not $NoConch) {
  Import-Module (Join-Path $RepoRoot 'tools\git\BuildConch.psm1') -Force -DisableNameChecking
  Enter-BuildConch -BuildDir $BuildDir
  try { & $MyInvocation.MyCommand.Path @PSBoundParameters -ConchChecked } finally { Exit-BuildConch }
  return
}
$BuildWorkbench = $WbEnabled -and ($WithWorkbench -or $All)
$BuildTests = (-not $NoTests) -and ($WithTests -or $All)

if ($WithPyDotTalk -and [string]::IsNullOrWhiteSpace($PythonExe)) {
  # FIRST since 2026-12-13: the base behind .venv312 (python.org 3.12, make_venv.ps1).
  $venvBasePython = $null
  $venvCfg = Join-Path $RepoRoot '.venv312\pyvenv.cfg'
  if (Test-Path -LiteralPath $venvCfg) {
    $homeLine = Get-Content -LiteralPath $venvCfg | Where-Object { $_ -match '^\s*home\s*=' } | Select-Object -First 1
    if ($homeLine) { $venvBasePython = Join-Path (($homeLine -split '=', 2)[1].Trim()) 'python.exe' }
  }
  $pythonCandidates = @(
    $venvBasePython,
    (Join-Path $RepoRoot 'build-labtalk\vcpkg_installed\x64-windows\tools\python3\python.exe'),
    (Join-Path $RepoRoot 'build\vcpkg_installed\x64-windows\tools\python3\python.exe'),
    $env:PYDOTTALK_PYTHON,
    $env:PY12,
    (Join-Path $RepoRoot 'pycrud\.venv\Scripts\python.exe')
  ) | Where-Object { -not [string]::IsNullOrWhiteSpace($_) }

  $PythonExe = $pythonCandidates | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
}

# VCPKG RESOLUTION, IN ORDER, AND IT SAYS WHICH ONE WON.
#
# This used to read $env:VCPKG_ROOT and nothing else, which is how a build run
# from an SD card at H:\ccode silently linked against C:\Users\deral\vcpkg --
# correct on this machine, wrong on any other, and reported as a bare path with
# no hint of where it came from.
#
# TWO VARIABLES NAME THE SAME THING IN THIS REPO AND THAT IS THE REAL TRAP:
# build.ps1 read VCPKG_ROOT while every preset in CMakePresets.json reads
# $env{VCPKG_INSTALLATION_ROOT}. Setting one satisfied half the build system.
# Both are consulted here now.
#
# The last candidate is the useful one for a portable clone: a vcpkg sitting
# BESIDE the repo (<parent>\vcpkg). On a card laid out as X:\ccode + X:\vcpkg
# that resolves on any drive letter with no environment variable at all. On a
# normal checkout the sibling does not exist and this changes nothing.
$vcpkgCandidates = @(
  @{ src = '-VcpkgRoot / VCPKG_ROOT';     root = $VcpkgRoot },
  @{ src = 'VCPKG_INSTALLATION_ROOT';     root = $env:VCPKG_INSTALLATION_ROOT },
  @{ src = 'a vcpkg beside the repo';     root = (Join-Path (Split-Path -Parent $RepoRoot) 'vcpkg') }
)

$Toolchain = $null
$ToolchainSource = $null
foreach ($c in $vcpkgCandidates) {
  if ([string]::IsNullOrWhiteSpace($c.root)) { continue }
  $candidate = Join-Path $c.root 'scripts\buildsystems\vcpkg.cmake'
  if (Test-Path -LiteralPath $candidate) {
    $Toolchain = $candidate
    $ToolchainSource = $c.src
    break
  }
}

Write-Host "RepoRoot: $RepoRoot"
Write-Host "BuildDir: $BuildDir"
Write-Host "Config:   $Config"
Write-Host "Triplet:  $VcpkgTriplet"
if ($WithPyDotTalk) {
  if ($PythonExe) {
    Write-Host "Python:   $PythonExe"
  } else {
    Write-Warning "pydottalk build requested but no Python executable was resolved. CMake will try its default discovery."
  }
}
if ($Toolchain) {
  Write-Host "vcpkg:    $Toolchain"
  Write-Host "          (from $ToolchainSource)"
} else {
  Write-Warning "vcpkg toolchain not found. Set VCPKG_ROOT or VCPKG_INSTALLATION_ROOT, pass -VcpkgRoot, or put a vcpkg beside the repo."
}

$ManifestFeatures = @()
if (-not $NoIndex) { $ManifestFeatures += 'index' }
if (-not $NoTV) { $ManifestFeatures += 'tv' }
if ($WithWx -or $WbEnabled) { $ManifestFeatures += 'wx' }
if ($WithPyDotTalk) { $ManifestFeatures += 'python' }
$ManifestFeatureValue = $ManifestFeatures -join ';'
if ($ManifestFeatureValue) {
  Write-Host "Features:  $ManifestFeatureValue"
}

# --- 1) Detect mixed-environment CMake cache and clean ---
$Cache = Join-Path $BuildDir 'CMakeCache.txt'
if ($UseNinja) {
  $RequestedGenerator = 'Ninja'
} else {
  $RequestedGenerator = 'Visual Studio 17 2022'
}
$RequestedPyDotTalk = if ($WithPyDotTalk) { 'ON' } else { 'OFF' }

if (Test-Path $Cache) {
  $cacheText = Get-Content $Cache -Raw
  $hasWSLPath = $cacheText -match '/mnt/' -or $cacheText -match '/home/'
  $hasWinPath = $cacheText -match '^[A-Z]:\\'
  $cwdIsWin   = $PWD.Path -match '^[A-Z]:\\'
  $generatorLine = ($cacheText -split "`r?`n" | Where-Object { $_ -like 'CMAKE_GENERATOR:*' } | Select-Object -First 1)
  $cacheGenerator = $null
  $cachedPyDotTalkLine = ($cacheText -split "`r?`n" | Where-Object { $_ -like 'BUILD_PYDOTTALK:*' } | Select-Object -First 1)
  $cachedPyDotTalk = $null
  if ($generatorLine) {
    $cacheGenerator = ($generatorLine -split '=', 2)[1]
  }
  if ($cachedPyDotTalkLine) {
    $cachedPyDotTalk = ($cachedPyDotTalkLine -split '=', 2)[1]
  }

  if ($cwdIsWin -and $hasWSLPath) {
    Write-Warning "CMakeCache points to WSL paths but you're in Windows PowerShell. Cleaning build/..."
    Remove-Item -Recurse -Force $BuildDir
  }
  elseif (-not $cwdIsWin -and $hasWinPath) {
    Write-Warning "CMakeCache points to Windows paths but you're in WSL. Cleaning build/..."
    Remove-Item -Recurse -Force $BuildDir
  }
  elseif ($cacheGenerator -and $cacheGenerator -ne $RequestedGenerator) {
    Write-Warning "CMakeCache generator '$cacheGenerator' does not match requested generator '$RequestedGenerator'. Cleaning build/..."
    Remove-Item -Recurse -Force $BuildDir
  }
  elseif ($cachedPyDotTalk -and $cachedPyDotTalk -ne $RequestedPyDotTalk) {
    Write-Warning "CMakeCache BUILD_PYDOTTALK='$cachedPyDotTalk' does not match requested BUILD_PYDOTTALK='$RequestedPyDotTalk'. Cleaning build/..."
    Remove-Item -Recurse -Force $BuildDir
  }
}

# Ensure build dir exists
if (!(Test-Path $BuildDir)) { New-Item -ItemType Directory -Path $BuildDir | Out-Null }

# --- 2) Configure ---
$generator = $RequestedGenerator

$configureArgs = @(
  '-S', $RepoRoot,
  '-B', $BuildDir,
  '-G', $generator,
  '-D', "CMAKE_BUILD_TYPE=$Config",
  '-D', ('DOTTALK_WITH_INDEX=' + ($(if ($NoIndex) { 'OFF' } else { 'ON' }))),
  '-D', ('DOTTALK_WITH_TV=' + ($(if ($NoTV) { 'OFF' } else { 'ON' }))),
  '-D', ('DOTTALK_WITH_GUI=' + ($(if ($GuiEnabled) { 'ON' } else { 'OFF' }))),
  '-D', ('DOTTALK_WITH_WX=' + ($(if ($WithWx) { 'ON' } else { 'OFF' }))),
  '-D', ('BUILD_PYDOTTALK=' + ($(if ($WithPyDotTalk) { 'ON' } else { 'OFF' }))),
  '-D', ('DOTTALK_BUILD_UIDEF_WORKBENCH=' + ($(if ($WbEnabled) { 'ON' } else { 'OFF' }))),
  '-D', ('DOTTALK_STAGE_WORKBENCH=' + ($(if ($WbEnabled) { 'ON' } else { 'OFF' }))),
  '-D', 'DOTTALK_WORKBENCH_WITH_CLI=OFF',   # named in the target list below when asked for
  '-D', "DOTTALK_PROFILE=DEV"
)
if (-not $UseNinja) { $configureArgs += @('-A','x64') }
if ($Toolchain) {
  $configureArgs += @(
    '-D', "CMAKE_TOOLCHAIN_FILE=$Toolchain",
    '-D', "VCPKG_TARGET_TRIPLET=$VcpkgTriplet",
    '-D', "VCPKG_MANIFEST_FEATURES=$ManifestFeatureValue"
  )
}
if ($WithPyDotTalk -and $PythonExe) {
  $pythonRoot = Split-Path -Parent $PythonExe
  $configureArgs += @(
    '-D', "Python3_EXECUTABLE=$PythonExe",
    '-D', "Python3_ROOT_DIR=$pythonRoot",
    '-D', "Python_ROOT_DIR=$pythonRoot",
    '-D', 'Python3_FIND_REGISTRY=NEVER',
    '-D', 'Python3_FIND_VIRTUALENV=STANDARD'
  )
}

# A named-target build over a configured tree skips the explicit configure. The generated
# build reruns CMake by itself when a CMake file, the commit or a globbed source list
# changed (CONFIGURE_DEPENDS). A switch that changes the configuration still configures.
$ConfigSwitches = @('UseNinja','VcpkgRoot','VcpkgTriplet','PythonExe','NoIndex','NoTV','NoGui',
                    'WithGui','WithWx','NoWorkbench','WithPyDotTalk') |
  Where-Object { $PSBoundParameters.ContainsKey($_) }
if ($Target -and -not $ConfigSwitches -and (Test-Path -LiteralPath $Cache)) {
  Write-Host ">>> Configure skipped: $BuildDir is configured, and the build reruns CMake if it must."
} else {
  Write-Host ">>> Running CMake configure..."
  cmake @configureArgs
  if ($LASTEXITCODE -ne 0) {
    throw "CMake configure failed with exit code $LASTEXITCODE"
  }
}

# --- 3) Build ---
#
# AIF-078, 2026-08-23 (steward: "fix it"). This block was a HARDCODED
# `--target dottalkpp` regardless of the switches, so -WithGui and -WithWx
# reached only the CONFIGURE step: they made the GUI targets exist in the
# solution and then never built them, while the summary above printed
# "DOTTALK_WITH_GUI : ON" / "DOTTALK_WITH_WX : ON" either way. A switch whose
# success looks identical whether the thing built or not is the same shape this
# lane keeps removing from the source -- and it is how a STALE
# dottalk_gui_core_async_smoke.exe reported PASS against a fixture that did not
# exist yet, 25 minutes before it was written.
#
# The target list is now DERIVED from the switches and PRINTED, so what the flag
# did is visible in the transcript instead of assumed. Guards mirror the CMake
# ones exactly (src/CMakeLists.txt:476-482): gui/core is added under
# DOTTALK_WITH_GUI *or* DOTTALK_WITH_WX, gui/wx only under DOTTALK_WITH_WX, and
# the async smoke target exists only when BUILD_TESTING is on -- which is read
# back from the CACHE rather than guessed, because naming a target that was
# never generated fails the whole build.
$Targets = @('dottalkpp')
if ($WithPyDotTalk) { $Targets += 'pydottalk' }

# BUILD_TESTING is read ONCE, here, and from the cache rather than guessed.
# It was previously read inside the GUI block, which meant a test target that
# is not GUI-conditional could not be reached at all.
$Testing = $false
$CacheFile = Join-Path $BuildDir 'CMakeCache.txt'
if (Test-Path $CacheFile) {
  $Testing = Select-String -Path $CacheFile -Pattern '^BUILD_TESTING:BOOL=ON' -Quiet
}

if ($WithWx -or ($GuiEnabled -and $BuildTests)) {
  $Targets += 'dottalk_gui_core'
  if ($Testing -and $BuildTests) {
    # dottalk_gui_core_async_smoke is declared by src/gui, not src/tests, so it
    # is NOT in the derived list below and is still named here.
    # dottalkpp_gui_match_count_test and dottalkpp_gui_area_membership_test used
    # to be named here too. They are gone on purpose: src/tests only CREATES
    # them when gui/core exists, so the derived list already carries exactly the
    # same guard without restating it.
    $Targets += 'dottalk_gui_core_async_smoke'
  }
}
if ($WithWx) { $Targets += 'dottalk_wb' }

# The house GUI and its native tests. dottalkpp already depends on the
# Workbench, so naming it here only makes the transcript say so. Its tests are
# registered with ctest by gui/uidef/CMakeLists.txt but are not in
# test_targets.txt (that list is src/tests only), so they are named here or
# ctest would grade binaries from an earlier build.
$WbTests = @('uidef_catalog_test','uidef_session_test','uidef_paths_test',
             'uidef_images_test','uidef_table_test','uidef_save_test',
             'uidef_memo_image_test','uidef_store_image_test','uidef_describe_test',
             'uidef_provider_test','uidef_metadata_test','uidef_grid_test','uidef_form_test',
             'uidef_data_local_test','uidef_metadata_server_test','uidef_two_client_test')
if ($BuildWorkbench) { $Targets += 'arctictalk_workbench' }
if ($WbEnabled) {
  if ($Testing -and $BuildTests) { $Targets += $WbTests }
  if (-not $BuildWorkbench -and -not $Target) {
    Write-Host ">>> NOT BUILT HERE: arctictalk_workbench (the house GUI). WORKBENCH refuses a copy from"
    Write-Host ">>>   another commit; bring it up to date with: .\build.ps1 -WithWorkbench"
  }
} else {
  # A Workbench an earlier build staged is now older than the CLI. Retire its
  # stamp so WORKBENCH refuses it by name instead of opening today's data with
  # older engine code.
  $WbStamp = Join-Path $RepoRoot 'dottalkpp\bin\arctictalk_workbench.stamp'
  if ($NoWorkbench -and (Test-Path -LiteralPath $WbStamp)) {
    Remove-Item -LiteralPath $WbStamp -Force
    Write-Warning ("-NoWorkbench: the house GUI was NOT rebuilt; its stamp in dottalkpp\bin " +
                   "was removed, so WORKBENCH refuses the old copy until a build without -NoWorkbench.")
  } else {
    Write-Host ">>> NOT BUILT HERE: arctictalk_workbench (the house GUI)."
  }
}

# THE GAP ABOVE IS CLOSED, 2026-09-11 (steward: "i was using .build to build").
#
# What stood here was a two-line hand-maintained list and a comment saying a
# hand-maintained list was the wrong answer. It named
# dottalkpp_relation_merge_test and dottalkpp_area_alloc_test out of the
# twenty-nine targets src/tests declares. The other twenty-seven were whatever
# an earlier full build had left on disk -- and on 2026-09-11 ctest reported
# dottalkpp_group_log_test PASSED from a binary compiled before eleven of that
# test's markers were written. A green suite that has not run the test is worse
# than a red one.
#
# The list is now DERIVED. src/tests/CMakeLists.txt writes every EXECUTABLE it
# created to build/test_targets.txt at configure time -- conditions included,
# so a target skipped for a missing VFP fixture or a GUI that is off is simply
# absent rather than named and unbuildable. Adding a test to src/tests adds it
# to this build with no edit to this file. See the reasoning at the end of
# src/tests/CMakeLists.txt.
#
# A MISSING FILE IS A THROW, NOT A SKIP. If BUILD_TESTING is ON and configure
# did not write the file, the only thing this script could do quietly is build
# no tests and let ctest grade yesterday's binaries -- which is the exact
# failure being removed. Configure runs above, unconditionally, and throws on
# its own failure, so reaching this with no file means something structural
# changed and the build should stop and say so.
if ($Testing -and $BuildTests) {
  $TestTargetFile = Join-Path $BuildDir 'test_targets.txt'
  if (-not (Test-Path $TestTargetFile)) {
    throw ("BUILD_TESTING is ON but '$TestTargetFile' was not written by " +
           "configure. src/tests/CMakeLists.txt writes it last; a missing file " +
           "means this run would build no test binaries and ctest would grade " +
           "whatever is already on disk.")
  }
  $DerivedTests = @(Get-Content -LiteralPath $TestTargetFile |
                    ForEach-Object { $_.Trim() } |
                    Where-Object { $_ -ne '' })
  if ($DerivedTests.Count -eq 0) {
    throw "'$TestTargetFile' is empty: configure created no test executables."
  }
  Write-Host (">>> Test targets derived from configure: " + $DerivedTests.Count)
  $Targets += $DerivedTests
}
if ($Testing -and -not $BuildTests -and -not $Target) {
  # Tests are built on request since 2026-12-24 (owner). BUILD_TESTING stays ON, so
  # ctest still runs whatever is on disk. That is how a stale binary gets graded
  # green, so this is said on every build that leaves them out.
  Write-Host ">>> NOT BUILT HERE: the test programs. Before ctest, run: .\build.ps1 -WithTests"
  Write-Host ">>>   ctest would otherwise grade programs from an earlier build."
}

# Named twice is built twice; the GUI block and the derived list can overlap,
# and a target may be handed to MSBuild only once.
$Targets = @($Targets | Select-Object -Unique)

# THE BBS SERVER IS PART OF THE HOUSE BUILD TOO, 2026-12-24 (owner: an engine change
# updates DotTalk++ and the servers). OI-022 (2026-09-20) left dottalk_bbsd out because a
# running daemon holds its exe and the link failed LNK1104. start_dtbbsd.ps1 rebuild
# (2026-12-13) links it while it runs, which removes that reason. The daemon belongs to a
# SYSTEM task, so only an elevated build restarts it; otherwise start_dtbbsd.ps1 says the
# old copy is still serving and gives the command.
$BbsdConfigured = (Test-Path $CacheFile) -and
  (Select-String -Path $CacheFile -Pattern '^DOTTALK_BUILD_BBSD:BOOL=ON' -Quiet)
$BbsdStep = $BbsdConfigured -and (-not $WithPyDotTalk) -and (-not $UseNinja) -and ($Config -eq 'Release')

# THE SQL SERVER IS PART OF THE HOUSE BUILD, 2026-12-24 (owner: "it should be in our build
# cycle as we update code automatically"). It has the engine compiled in, so a server left
# out falls behind every engine fix. It used to be built only as a Workbench test helper,
# and a running server failed that link with LNK1104. start_sqld.ps1 rebuild links it while
# it runs, then restarts it if nobody is connected.
#
# It is its own step, after the main one, because of that lock. sqld_smoke rides along: it
# depends on x64base_sqld, and ctest graded an older copy while nothing here built it.
# Release Visual Studio builds only; a Ninja or Debug build links it plainly and leaves a
# running server alone.
$SqldConfigured = (-not $NoIndex) -and (-not $WithPyDotTalk) -and (Test-Path $CacheFile) -and
  (Select-String -Path $CacheFile -Pattern '^DOTTALK_BUILD_SQLD:BOOL=ON' -Quiet)
$SqldStep = $SqldConfigured -and (-not $UseNinja) -and ($Config -eq 'Release')
if ($SqldConfigured -and -not $SqldStep) {
  $Targets += 'x64base_sqld'
  if ($Testing -and $BuildTests) { $Targets += 'sqld_smoke' }
}

# The scratch server REGRESSION RUN JDBC_COMPARE starts (AIF-196 step 4). Its own program,
# so a running x64base_sqld never blocks its link.
if ($SqldConfigured -and $Testing -and $BuildTests) { $Targets += 'sqld_test_host' }

$SqldSmoke = $Testing -and $BuildTests

# -Target: exactly the named targets, nothing beside them. The two servers keep their own
# steps, because a plain link of a running server fails with LNK1104.
if ($Target) {
  $Targets = $Target
  $BbsdStep = $BbsdStep -and ($Target -contains 'dottalk_bbsd')
  if ($BbsdStep) { $Targets = @($Targets | Where-Object { $_ -ne 'dottalk_bbsd' }) }
  $SqldSmoke = $Target -contains 'sqld_smoke'
  $SqldStep = $SqldStep -and ($SqldSmoke -or $Target -contains 'x64base_sqld')
  if ($SqldStep) { $Targets = @($Targets | Where-Object { $_ -notin 'x64base_sqld', 'sqld_smoke' }) }
  Write-Host (">>> ONLY the named target(s): " + ($Target -join ', '))
  Write-Host ">>>   Every other program and test keeps its last build. Before ctest, name the tests you run."
}

if (-not $Target) {
Write-Host ">>> NOT BUILT HERE: memo_zoo -- the AIF-070 memo zoo stress harness."
Write-Host ">>>   A standalone soak target, not part of the product or the suite, so it"
Write-Host ">>>   is left out of the default build rather than paying for it every time."
Write-Host ">>>   IT IS NOT OPTIONAL EVIDENCE, THOUGH: four recorded seeds, 20,500"
Write-Host ">>>   generations, 104,044 operations, zero divergences. Replay all four:"
Write-Host ">>>   .\run-memo-zoo-soak.ps1"
Write-Host ">>>   Or build it alone:"
Write-Host (">>>   cmake --build " + $BuildDir + " --config " + $Config + " --target memo_zoo")
}

if ($Targets) {   # empty when -Target names only servers, which have their own steps below
  Write-Host (">>> Building target(s): " + ($Targets -join ', '))
  if ($UseNinja) {
    cmake --build $BuildDir --target $Targets
  } else {
    cmake --build $BuildDir --config $Config --target $Targets
  }
  if ($LASTEXITCODE -ne 0) {
    $hint = if ($Target) { '. If it says a project file does not exist, that target name is wrong or is switched off in this build tree' } else { '' }
    throw "CMake build failed with exit code $LASTEXITCODE$hint"
  }
}

# --- 3a) The BBS server (see $BbsdStep above) ---
if ($BbsdStep) {
  Write-Host ">>> Building the BBS server: dottalk_bbsd"
  & (Join-Path $RepoRoot 'start_dtbbsd.ps1') rebuild -BuildDir $BuildDir
  if ($LASTEXITCODE -ne 0) { throw "BBS server build or restart failed (exit $LASTEXITCODE); see above." }
}

# --- 3b) The SQL server (see $SqldStep above) ---
if ($SqldStep) {
  Write-Host ">>> Building the SQL server: x64base_sqld"
  & (Join-Path $RepoRoot 'start_sqld.ps1') rebuild -BuildDir $BuildDir -WithSmoke:$SqldSmoke
}

if ($Target) {
  Write-Host "Built OK: $($Target -join ', ') ($Config, $BuildDir)"
  return
}

# --- 4) Locate executable ---
$CandidatePaths = @(
  (Join-Path $BuildDir "bin\$Config\dottalkpp.exe"),
  (Join-Path $BuildDir "$Config\dottalkpp.exe"),
  (Join-Path $BuildDir "dottalkpp.exe"),
  (Join-Path $BuildDir "Release\dottalkpp.exe"),
  (Join-Path $BuildDir "Debug\dottalkpp.exe"),
  (Join-Path $BuildDir "src\$Config\dottalkpp.exe")
)

$exe = $null
foreach ($p in $CandidatePaths) { if (Test-Path $p) { $exe = $p; break } }

if ($exe) {
  Write-Host "Built OK: $exe"
} else {
  Write-Warning "Built, but couldn't find dottalkpp.exe in expected locations."
  Write-Host "Checked:"
  $CandidatePaths | ForEach-Object { Write-Host "  $_" }
}

if ($WithPyDotTalk) {
  $pydCandidates = @(
    (Join-Path $BuildDir "python\pydottalk.cp312-win_amd64.pyd"),
    (Join-Path $BuildDir "python\pydottalk.cp313-win_amd64.pyd"),
    (Join-Path $BuildDir "python\pydottalk.cp311-win_amd64.pyd"),
    (Join-Path $BuildDir "$Config\pydottalk.cp313-win_amd64.pyd"),
    (Join-Path $BuildDir "$Config\pydottalk.cp312-win_amd64.pyd"),
    (Join-Path $BuildDir "$Config\pydottalk.cp311-win_amd64.pyd")
  )

  $pyd = $pydCandidates | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
  if ($pyd) {
    Write-Host "Built OK: $pyd"
  } else {
    Write-Warning "Built with BUILD_PYDOTTALK=ON, but couldn't find the built pydottalk module in expected locations."
    $pydCandidates | ForEach-Object { Write-Host "  $_" }
  }
}
