# @dottalk.file v1
# subsystem: build
# layer: launcher
# owns: running the CLI over dottalkpp/data after staging the newest built dottalkpp.exe
# project: project.x64base.runtime
# lane: AIF-118
# owner: member.derald
# status: candidate
# entry: ./datarun.ps1 [-Config Release|Debug] [-NoStage] [-CommandLines '<line>','<line>']
# invoked_by: manual
[CmdletBinding(PositionalBinding = $false)]  # so "--script <file>" reaches the exe, not -CommandLines and -Config
param(
    [string[]]$CommandLines,

    # Run the copy already in dottalkpp\bin without looking for a newer build (saves the build-tree
    # scan; use it for repeated scripted runs right after a build has been staged once).
    [switch]$NoStage,

    # Which build to stage: Release (the house build, default) or Debug (for diagnosis).
    # Stops with the build command if that configuration has not been built. Not with -NoStage.
    [ValidateSet('Release', 'Debug')]
    [string]$Config = 'Release',

    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$AppArgs
)

$ErrorActionPreference = "Stop"

. (Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) "launch-common.ps1")

# Pass -Config on only when it was given, so -NoStage alone still works and -NoStage -Config is refused.
$cfgArg = @{}
if ($PSBoundParameters.ContainsKey('Config')) { $cfgArg.Config = $Config }

Invoke-DotTalkCliRuntime -EntryScriptPath $MyInvocation.MyCommand.Path -CommandLines $CommandLines -AppArgs $AppArgs -NoStage:$NoStage @cfgArg
