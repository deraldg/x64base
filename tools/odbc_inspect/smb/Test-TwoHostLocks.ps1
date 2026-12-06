# @dottalk.file v1
# subsystem: bindings
# layer: test
# owns: two-host table-lock ownership and stale-owner checks
# project: project.x64base.odbc
# lane: AIF-177
# owner: member.derald
# status: experimental
# entry: pwsh -File tools/odbc_inspect/smb/Test-TwoHostLocks.ps1 -Mode Try -Exe dottalkpp/bin/dottalkpp.exe -Table \\server\share\probe.dbf
# invoked_by: manual

<#
.SYNOPSIS
  WM-12 (AIF-177; AIF-178 F-4): two machines, one table on a share. Shows
  whether one host respects the other's table lock, and that a crashed host's
  lock is cleared only by that host.

.DESCRIPTION
  Drives a real dottalkpp (the CLI, the same lock code the ODBC driver uses).

    -Mode Hold      USE the table, LOCK TABLE, keep it for -Seconds, then quit
    -Mode HoldKill  the same, then KILL the process: the lock is left behind,
                    with a pid that is dead on this machine
    -Mode Try       USE the table, LOCK WHO, LOCK TABLE, LOCK WHO, quit

  Run Hold on one machine and Try on the other while it holds. Every run
  appends to -Log, and prints the lock file as it stood.

  Windows PowerShell 5.1 or PowerShell 7. Nothing is installed.

.EXAMPLE
  .\Test-TwoHostLocks.ps1 -Mode Hold -Exe .\bin\dottalkpp.exe -Table \\GRIMWOOD\x64wm12\data\T12.dbf -Seconds 90
#>
param(
    [Parameter(Mandatory)][ValidateSet('Hold','HoldKill','Try')][string]$Mode,
    [Parameter(Mandatory)][string]$Exe,
    [Parameter(Mandatory)][string]$Table,
    [int]$Seconds = 60,
    [string]$Log = (Join-Path $PSScriptRoot "two-host-$env:COMPUTERNAME.txt")
)
$ErrorActionPreference = 'Stop'
$Exe = (Resolve-Path $Exe).Path
$work = Join-Path ([IO.Path]::GetTempPath()) 'x64wm12-work'
New-Item -ItemType Directory -Force $work | Out-Null

if (-not ('WmHolder' -as [type])) {
Add-Type -TypeDefinition @'
using System; using System.Diagnostics; using System.Text;
public class WmHolder {
    public Process P; public StringBuilder Sb = new StringBuilder();
    public WmHolder(string exe, string cwd) {
        var psi = new ProcessStartInfo(exe);
        psi.WorkingDirectory = cwd; psi.RedirectStandardInput = true;
        psi.RedirectStandardOutput = true; psi.RedirectStandardError = true; psi.UseShellExecute = false;
        P = Process.Start(psi);
        P.OutputDataReceived += (s, e) => { if (e.Data != null) lock (Sb) Sb.AppendLine(e.Data); };
        P.ErrorDataReceived  += (s, e) => { if (e.Data != null) lock (Sb) Sb.AppendLine(e.Data); };
        P.BeginOutputReadLine(); P.BeginErrorReadLine();
    }
    public void Send(string line) { P.StandardInput.WriteLine(line); P.StandardInput.Flush(); }
    public string Text() { lock (Sb) return Sb.ToString(); }
}
'@
}

function Show-LockFile([string]$when) {
    $lf = "$Table.lock"
    $body = if (Test-Path -LiteralPath $lf) { (Get-Content -LiteralPath $lf) -join ' | ' } else { '(no lock file)' }
    "  lock file $when : $body"
}

$out = New-Object System.Collections.Generic.List[string]
$out.Add("=== $(Get-Date -Format s) $env:COMPUTERNAME Mode=$Mode Table=$Table")
$out.Add((Show-LockFile 'before'))
$h = New-Object WmHolder -ArgumentList $Exe, $work
$out.Add("  dottalkpp pid $($h.P.Id)")
# Windows PowerShell 5.1 starts the child's stdin with a UTF-8 byte order
# mark, which would make the first command unknown. Spend it on a comment line.
$h.Send('&& wm12')
$h.Send("USE $Table")
if ($Mode -eq 'Try') {
    $h.Send('LOCK WHO'); $h.Send('LOCK TABLE'); $h.Send('LOCK WHO')
    Start-Sleep 3
    $out.Add((Show-LockFile 'after LOCK TABLE'))
    $h.Send('QUIT'); $h.P.StandardInput.Close(); [void]$h.P.WaitForExit(20000)
} else {
    $h.Send('LOCK TABLE'); $h.Send('LOCK WHO')
    Start-Sleep 3
    $out.Add((Show-LockFile 'while held'))
    Write-Host "Holding the table lock for $Seconds seconds (pid $($h.P.Id)). Run -Mode Try on the other machine now."
    Start-Sleep $Seconds
    if ($Mode -eq 'HoldKill') {
        $h.P.Kill(); [void]$h.P.WaitForExit(10000)
        $out.Add("  KILLED pid $($h.P.Id): its lock is left behind")
    } else {
        $h.Send('QUIT'); $h.P.StandardInput.Close(); [void]$h.P.WaitForExit(20000)
    }
    Start-Sleep 1
    $out.Add((Show-LockFile 'at the end'))
}
Start-Sleep 1
foreach ($line in ($h.Text() -split "`r?`n")) {
    if ($line -match 'LOCK|lock|Opened|held|refused|owner|member') { $out.Add("  | $line") }
}
$out | ForEach-Object { Write-Host $_ }
$out | Add-Content -LiteralPath $Log
Write-Host "Logged to $Log"
