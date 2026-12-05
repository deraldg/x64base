# Network-share checks (AIF-177, WM-12)

What the lock and journal code relies on when a data root is on a share, and
whether two hosts respect each other's locks. Record:
`docs/maintenance/X64BASE_ODBC_WRITE_MODE_SCOPING_V1.md`, s15.1, "WM-12".

| Script | What it measures | Needs |
| --- | --- | --- |
| `Measure-SmbSemantics.ps1 -PathA <folder> -PathB <same folder by another name>` | exclusive create (CREATE_NEW) raced from both names, a lock body read at once from the other name, delete while the other name holds a handle, append + flush visibility | 64-bit PowerShell 7; a share (the admin share `\\localhost\C$` will do on one machine) |
| `Test-TwoHostLocks.ps1 -Mode Hold\|HoldKill\|Try -Exe <dottalkpp.exe> -Table <dbf>` | one live `dottalkpp` holds a table lock; another, on another machine, tries to take it | a `dottalkpp` runtime folder on each machine; Windows PowerShell 5.1 or 7 |

`Test-TwoHostLocks.ps1` drives the CLI, which uses the same lock code
(`src/xbase/xbase_locks.cpp`) as the ODBC driver. The driver's own checks are
the `wm12.*` probes in `../probes.psd1`, which plant another host's lock file.

## The two-machine run

Grimwood shares a folder; a second Windows machine (the Surface) runs the
same build from its own disk against the share. Three cases:

1. Grimwood holds the lock; the second machine is refused, and the message
   names GRIMWOOD.
2. The second machine holds it; Grimwood is refused, naming that machine.
3. The second machine holds it and is killed (a crash). Grimwood is still
   refused: a pid means nothing across machines. The second machine then
   takes the lock back itself, because on its own host the pid is provably
   dead.

### On Grimwood, once (an elevated PowerShell)

```powershell
New-Item -ItemType Directory -Force D:\x64wm12\data, D:\x64wm12\kit | Out-Null
Get-ChildItem D:\code\ccode\build-odbc-inspect\inspection-work -Recurse -Filter customers.dbf | Select-Object -First 1 | Copy-Item -Destination D:\x64wm12\data\T12.dbf
Copy-Item D:\code\ccode\dottalkpp\bin D:\x64wm12\kit\bin -Recurse -Force
Copy-Item D:\code\ccode\tools\odbc_inspect\smb\Test-TwoHostLocks.ps1 D:\x64wm12\kit\
New-SmbShare -Name x64wm12 -Path D:\x64wm12 -ChangeAccess "$env:USERDOMAIN\$env:USERNAME"
```

If the other machine cannot open `\\GRIMWOOD\x64wm12`, turn on file sharing
for the private network profile:
`Get-NetFirewallRule -DisplayGroup 'File and Printer Sharing' | Enable-NetFirewallRule`.

### On the second machine, once

Open `\\GRIMWOOD\x64wm12` in File Explorer (sign in with your Grimwood
account if asked), and copy the `kit` folder to the local disk or SD card,
for example `E:\x64wm12kit`.

### The three cases

Each machine keeps its own PowerShell window. On Grimwood:

```powershell
$t = 'D:\x64wm12\kit\Test-TwoHostLocks.ps1'
$exe = 'D:\x64wm12\kit\bin\dottalkpp.exe'
$tbl = 'D:\x64wm12\data\T12.dbf'
$log = 'D:\x64wm12\two-host-GRIMWOOD.txt'
```

On the second machine (change `E:` to the card's letter):

```powershell
$t = 'E:\x64wm12kit\Test-TwoHostLocks.ps1'
$exe = 'E:\x64wm12kit\bin\dottalkpp.exe'
$tbl = '\\GRIMWOOD\x64wm12\data\T12.dbf'
$log = "\\GRIMWOOD\x64wm12\two-host-$env:COMPUTERNAME.txt"
```

1. Grimwood: `powershell -ExecutionPolicy Bypass -File $t -Mode Hold -Exe $exe -Table $tbl -Log $log -Seconds 90`
   While it holds, second machine: `powershell -ExecutionPolicy Bypass -File $t -Mode Try -Exe $exe -Table $tbl -Log $log`
   Expected: `LOCK: failed (lock exists (held from host GRIMWOOD))`.
2. Second machine: the same Hold line. While it holds, Grimwood: the Try line.
   Expected: refused, naming the second machine.
3. Second machine: `powershell -ExecutionPolicy Bypass -File $t -Mode HoldKill -Exe $exe -Table $tbl -Log $log -Seconds 5`
   Then Grimwood: the Try line. Expected: still refused (another host's lock
   is never taken, even with its process gone).
   Then the second machine: the Try line. Expected: `LOCK: table locked.`
   (its own dead lock, reclaimed).

Both logs end up in `D:\x64wm12` on Grimwood. Afterwards:
`Remove-SmbShare -Name x64wm12 -Force` (elevated) and delete `D:\x64wm12`.
