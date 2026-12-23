# Windows check for agent objects phase A2 (AIF-204, DQ-0036): MERMAID charts
# (PR 733) and the Workbench Agents menu and chart window (PR 739).
# Builds dottalkpp (which builds and stages arctictalk_workbench) in the
# existing D:\code\ccode build (Release), stages the fresh exe, runs the
# AGENT_MERMAID spec and the DESCRIBE specs, then the Workbench chart smoke
# twice: text only (no outside programs), and drawn through mermaid-cli from
# D:\dev\x64base-site\node_modules when it is there.
# Run:  pwsh -NoProfile -File D:\code\ccode\tmp\Check-AGENTCHART-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$outDir = Join-Path $data "tmp\agentchart_check_$stamp"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null
$transcript = Join-Path $outDir 'transcript.log'
$runLog = Join-Path $outDir 'runs.log'
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    $PSNativeCommandUseErrorActionPreference = $false
    git merge-base --is-ancestor origin/claude/aif-204-a2-gui HEAD 2>$null
    $merged = ($LASTEXITCODE -eq 0)
    $PSNativeCommandUseErrorActionPreference = $true
    if (-not $merged -and -not (Test-Path 'gui\uidef\wx_agent_chart.cpp')) {
        throw 'PR 739 is not in this development yet (gui\uidef\wx_agent_chart.cpp is missing). Sync, then run this script again.'
    }
    $verdicts['PR 733 + 739 present'] = 'PASS'

    . $(if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'CheckWait.ps1'))) { Join-Path $PSScriptRoot 'CheckWait.ps1' } else { 'D:\code\ccode\tools\checks\pr\CheckWait.ps1' })
    Write-Host 'Building dottalkpp and the Workbench (output in runs.log)...'
    Invoke-CheckBuild -BuildArgs @('--build', 'build', '--target', 'dottalkpp', '--config', 'Release') -RunLog $runLog -Verdicts $verdicts
    $warnings = @(Select-String -Path $runLog -Pattern 'wx_agent_chart|agent_mermaid_chart|agent_render' | Where-Object { $_.Line -match 'warning C\d{4}' })
    $verdicts['New files: compiler warnings'] = if ($warnings.Count) { "WARN ($($warnings.Count); first: $($warnings[0].Line.Trim().Substring(0, [Math]::Min(160, $warnings[0].Line.Trim().Length))))" } else { 'none' }

    $built = Join-Path (Get-Location) 'build\src\Release\dottalkpp.exe'
    $rt = Join-Path (Get-Location) 'dottalkpp\bin\dottalkpp.exe'
    if (-not (Test-Path $rt) -or (Get-Item $rt).LastWriteTime -lt (Get-Item $built).LastWriteTime) {
        try { Copy-Item -LiteralPath $built -Destination $rt -Force; $verdicts['Runtime exe staged'] = 'PASS' }
        catch {
            $aside = "$rt.held_$stamp"
            Rename-Item -LiteralPath $rt -NewName (Split-Path $aside -Leaf)
            Copy-Item -LiteralPath $built -Destination $rt -Force
            $verdicts['Runtime exe staged'] = "PASS (old copy was held; renamed to $(Split-Path $aside -Leaf))"
        }
    }
    else { $verdicts['Runtime exe staged'] = 'PASS (already current)' }

    $wb = Get-ChildItem -Path (Join-Path (Get-Location) 'build') -Recurse -Filter 'arctictalk_workbench.exe' -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -match '\\Release\\' } | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (-not $wb) { throw 'no Release arctictalk_workbench.exe under D:\code\ccode\build' }
    $verdicts['Workbench exe'] = "$($wb.FullName) ($($wb.LastWriteTime.ToString('HH:mm')))"

    Enter-CheckData -Verdicts $verdicts
    foreach ($spec in 'AGENT_MERMAID', 'DESCRIBE', 'DESCRIBE_STORED') {
        $rel = "tmp\agentchart_check_$stamp\spec_$($spec.ToLower()).log"
        .\datarun.ps1 -CommandLines "REGRESSION RUN $spec QUIET LOG $rel" *>&1 | Out-File -Append -FilePath $runLog
        if ((Get-Content $runLog -Raw) -match 'could NOT copy the freshly-built exe') { throw 'datarun ran an old exe; close any dottalkpp and run again' }
        $log = Join-Path $data $rel
        $verdicts["Spec $spec"] = if (-not (Test-Path $log)) { 'FAIL (no spec log written; see runs.log)' }
            elseif (Select-String -Path $log -Pattern "${spec}: PASS" -Quiet) { 'PASS' }
            else { "FAIL (see $log)" }
    }

    # The Workbench chart smoke: Agents > Chart table data on STUDENTS by MAJOR (pie).
    $students = Join-Path $data 'dbf\x64\STUDENTS.dbf'
    $catalog = Join-Path $data 'workspaces\WORKSPACES.dbf'
    $mmdc = 'D:\dev\x64base-site\node_modules\.bin\mmdc.cmd'
    $runs = [ordered]@{ 'text only' = $false }
    if (Test-Path $mmdc) { $runs['drawn'] = $true } else { $verdicts['Chart smoke (drawn)'] = "SKIPPED (no mermaid-cli at $mmdc)" }
    foreach ($name in $runs.Keys) {
        $draw = $runs[$name]
        $tag = $name -replace ' ', '_'
        $report = Join-Path $outDir "chart_smoke_$tag.txt"
        $capture = Join-Path $outDir "chart_smoke_$tag.png"
        $env:DOTTALK_ALLOW_HOST_COMMANDS = if ($draw) { '1' } else { $null }
        $env:DOTTALK_MERMAID_CLI = if ($draw) { "`"$mmdc`"" } else { $null }
        $p = Start-Process -FilePath $wb.FullName -PassThru -ArgumentList @(
            '--catalog', "`"$catalog`"", '--smoke', "`"$report`"", '--private-session',
            '--chart-smoke', '--table-source', "`"$students`"", '--chart-by', 'MAJOR', '--capture', "`"$capture`"")
        if (-not $p.WaitForExit(180000)) { Stop-Process -Id $p.Id -Force; $verdicts["Chart smoke ($name)"] = 'FAIL (no exit in 180 s; stopped)'; continue }
        Remove-Item Env:DOTTALK_ALLOW_HOST_COMMANDS, Env:DOTTALK_MERMAID_CLI -ErrorAction SilentlyContinue
        if (-not (Test-Path $report)) { $verdicts["Chart smoke ($name)"] = "FAIL (exit $($p.ExitCode), no report)"; continue }
        $r = Get-Content $report -Raw
        $ok = ($r -match '(?m)^chart_ok=1') -and $r.StartsWith('PASS')
        $png = $r -match '(?m)^chart_png=1'
        $verdicts["Chart smoke ($name)"] = if (-not $ok) { "FAIL (see $report)" }
            elseif ($draw -and -not $png) { "WARN (window opened, but mermaid-cli drew no PNG; see $report)" }
            elseif ($draw) { 'PASS (pie drawn in the window)' } else { 'PASS (text shown in the window)' }
    }
}
catch {
    $verdicts['Script stopped'] = $_.Exception.Message
    if (Test-Path $runLog) {
        $errs = Select-String -Path $runLog -Pattern 'error (C|LNK|MSB)\d{4}' | Select-Object -Last 8
        foreach ($e in $errs) { $t = $e.Line.Trim(); Write-Host ('  ' + $t.Substring(0, [Math]::Min(200, $t.Length))) }
    }
}
finally {
    Remove-Item Env:DOTTALK_ALLOW_HOST_COMMANDS, Env:DOTTALK_MERMAID_CLI -ErrorAction SilentlyContinue
    if (Get-Command Exit-CheckData -ErrorAction SilentlyContinue) { Exit-CheckData }
    Write-Host ''
    Write-Host '==== Agent objects A2 (charts + Workbench) check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-34} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Logs and captures: $outDir"
    Stop-Transcript | Out-Null
}
