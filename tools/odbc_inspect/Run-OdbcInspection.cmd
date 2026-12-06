@echo off
REM @dottalk.file v1
REM subsystem: bindings
REM layer: launcher
REM owns: interactive 64-bit PowerShell inspection launcher
REM project: project.x64base.odbc
REM lane: AIF-177
REM owner: member.derald
REM status: experimental
REM entry: tools\odbc_inspect\Run-OdbcInspection.cmd -Label manual
REM invoked_by: manual
rem ODBC inspection harness launcher (AIF-177). Double-click safe: runs
rem Invoke-OdbcInspection.ps1 in 64-bit PowerShell 7 with no profile, from any
rem folder, and keeps the window open. Arguments pass through, e.g.
rem   Run-OdbcInspection.cmd -Label ODBC-012
setlocal
set "PWSH=C:\Program Files\PowerShell\7\pwsh.exe"
if not exist "%PWSH%" (
  echo 64-bit PowerShell 7 was not found at %PWSH%.
  pause
  exit /b 2
)
"%PWSH%" -NoProfile -ExecutionPolicy Bypass -File "%~dp0Invoke-OdbcInspection.ps1" %*
set "RC=%ERRORLEVEL%"
echo.
echo Exit code %RC% (0 = gate passed, 1 = gate failed, 2 = harness could not run).
pause
exit /b %RC%
