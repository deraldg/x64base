# @dottalk.file v1
# subsystem: labtalk.campus
# layer: launcher
# owns: one entry point for the LabTalk campus spine (status, list, up, stop of campus services)
# project: project.labtalk.campus
# lane: AIF-194
# owner: member.derald
# status: candidate
# entry: .\campus.ps1 status|list|up <service>|stop <service>
#
# Thin wrapper: picks the repo venv python (PyYAML) the same way
# launch_portal.ps1 does and runs src\labtalk\campus\cli.py. The services
# themselves are listed in labtalk\registries\campus_services.yaml.
#
#   .\campus.ps1 status               probe every service on loopback; changes nothing
#   .\campus.ps1 list
#   .\campus.ps1 up moodle_sandbox    opens its own window and keeps WSL alive; leave it open
#   .\campus.ps1 stop moodle_sandbox
param(
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$CampusArgs
)

$ErrorActionPreference = "Stop"
$repoRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
. (Join-Path $repoRoot "launch-common.ps1")

$cli = Join-Path $repoRoot "src\labtalk\campus\cli.py"
Assert-DotTalkPath -LiteralPath $cli -Label "campus spine CLI"

if (-not $CampusArgs) { $CampusArgs = @('status') }
$python = Resolve-LabTalkPython -RepoRoot $repoRoot -RequireTk $false

Push-Location $repoRoot
try {
    & $python $cli @CampusArgs
    Set-DotTalkLastExitCode
}
finally {
    Pop-Location
}
