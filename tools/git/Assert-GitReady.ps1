# @dottalk.file v1
# subsystem: coordination
# layer: helper
# owns: taking the conch: the preflight every commit or landing script runs before it writes to a shared git tree
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: . .\tools\git\Assert-GitReady.ps1
# invoked_by: commit and landing scripts handed to the maintainer
<#
.SYNOPSIS
  Preflight for commit and landing scripts in D:\code\ccode. Dot-source it,
  then call Assert-GitReady before the first git write and Assert-StagedOnly
  around every `git add`.

  House term: this is how a script TAKES THE CONCH (labtalk/ai_portal/AI_GLOSSARY_V1.md,
  after the conch in William Golding's Lord of the Flies, 1954: only the one
  holding the conch may speak). In git the physical conch is .git\index.lock.
  A git lock with no git running is stale: everyone still waits on it.

.DESCRIPTION
  Why this exists (2026-12-10): two handed-over commit scripts hit a zero-byte
  .git\index.lock left by a cloud thread that ran git over the mount. One kept
  going after `git add` failed, because in PowerShell 7 $ErrorActionPreference
  does not cover native commands, and ran its push anyway.

  Dot-sourcing this file does two things in the CALLER's scope:
    * $ErrorActionPreference = 'Stop'
    * $PSNativeCommandUseErrorActionPreference = $true
      -> any git (or other exe) that exits non-zero now THROWS and stops the
         script. A command that is allowed to exit non-zero (for example
         `git diff --quiet`) must be wrapped:
           $PSNativeCommandUseErrorActionPreference = $false; git diff --quiet; $rc = $LASTEXITCODE
           $PSNativeCommandUseErrorActionPreference = $true

  Assert-GitReady checks, in order, and throws with plain instructions:
    1. the repo is a git work tree;
    2. no git lock file (index.lock, HEAD.lock, config.lock, packed-refs.lock,
       the branch ref lock). It waits up to -WaitSeconds for a live git to
       finish, then stops and says whether the lock looks stale (no git process
       running on this computer) and prints the exact Move-Item line. It never
       moves or deletes a lock itself: git's own rule, and a cloud thread's git
       over the mount is invisible to this computer's process list;
    3. no rebase, merge, cherry-pick, revert or bisect in progress;
    4. HEAD is on the expected branch (default: development).
    5. With -Lane (branch-and-PR workflow, owner ruling 2026-12-10): the
       branch is a lane name `<agent>/<lane>` (not development, main,
       codex/work, promote/* or promotion/*), and the repo is a LINKED
       worktree, never the shared D:\code\ccode tree. Each lane has its own
       index, so two sessions can no longer stage into one commit.
       Workflow: docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md.

  -Conch (AIF-195 C3, rulings C-a..C-o approved 2026-12-11): before the local
  checks, take the repository's lease from the BBS daemon (dottalk_bbsd,
  127.0.0.1:8765 or DOTTALK_BBS_PORT): key from the repository (git:ccode for
  D:\code\ccode and all its worktrees; -ConchKey or X64BASE_CONCH_KEY to
  override), TTL -ConchTtl (900 s), FIFO queue with -ConchWaitSeconds (1800 s),
  a background renew every TTL/3. The calling script must end with
  `finally { Release-Conch }` and call `Assert-ConchHeld -Before 'git push'`
  right before each commit, merge or push (fencing re-check, C-m). Member:
  X64BASE_CONCH_MEMBER, else -ConchMember, else member.ai.claude.cowork; token
  X64BASE_CONCH_TOKEN or the member's token file from USER TOKEN. Daemon down,
  no token or no permission: loud warning, a row in conch_fallback.log, local
  rule only (C-j); -RequireConch stops instead. New-LanePR, Sync-Development
  and Sync-SetAside take it by default (-NoConch to skip).

  Assert-StagedOnly prints `git diff --cached --name-status` and throws if any
  staged path (both sides of a rename) is not in -Allowed. Call it BEFORE
  `git add` (catches another session's staged files) and AFTER it.

  Assert-CommittedOnly reads the finished commits instead of the staging area:
  it throws if any path changed between -Since and HEAD is not in -Allowed. A
  file staged while the pre-commit hook runs is committed after the last
  Assert-StagedOnly has looked (seen in a staged test, 2026-12-25), so call this
  AFTER `git commit` and again before `git push`. An allowed path that did not
  change is fine. It checks names, not contents. -WholeLane says that the range
  is every commit of the lane, which changes only the advice in the message.

.EXAMPLE
  param([switch]$DryRun)
  . 'D:\code\ccode\tools\git\Assert-GitReady.ps1'
  Assert-GitReady -Repo 'D:\code\ccode' -Branch 'development' -Conch
  try {
  $mine = @('docs/foo.md')
  Assert-StagedOnly -Allowed $mine -Label 'before add'
  if ($DryRun) { Write-Host 'DRY RUN OK'; return }
  git add -- $mine
  Assert-StagedOnly -Allowed $mine -Label 'after add'
  Assert-ConchHeld -Before 'git commit'
  git commit -m 'docs: foo' -- $mine
  } finally { Release-Conch }
#>

if ($PSVersionTable.PSVersion -lt [version]'7.3') {
  throw "STOP: Assert-GitReady needs PowerShell 7.3 or newer (this is $($PSVersionTable.PSVersion)). Run the script with pwsh, not Windows PowerShell 5.1."
}
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true

function Get-GitReadyPath {
  # Resolve a path inside the git dir the way git does (handles worktrees).
  param([Parameter(Mandatory)][string]$Name)
  $p = (& git rev-parse --git-path $Name).Trim()
  if (-not [System.IO.Path]::IsPathRooted($p)) { $p = Join-Path (Get-Location).Path $p }
  return [System.IO.Path]::GetFullPath($p)
}

function Get-GitReadyProcesses {
  # Every git-family process on THIS computer. A cloud VM's git is not visible.
  $procs = @()
  if ($IsWindows) {
    try {
      $procs = @(Get-CimInstance Win32_Process -Filter "Name LIKE 'git%'" -ErrorAction Stop |
        ForEach-Object { '{0,7}  {1}' -f $_.ProcessId, ($(if ($_.CommandLine) { $_.CommandLine } else { $_.Name })) })
    } catch { $procs = @() }
  }
  if ($procs.Count -eq 0) {
    $procs = @(Get-Process -ErrorAction SilentlyContinue |
      Where-Object { $_.ProcessName -like 'git*' } |
      ForEach-Object { '{0,7}  {1}' -f $_.Id, $_.ProcessName })
  }
  return ,$procs
}

function Test-LaneBranchName {
  # Mirrors is_lane_branch_name() in tools/staging/repository_role_guard.py.
  param([string]$Name)
  if ([string]::IsNullOrWhiteSpace($Name)) { return $false }
  if (@('main', 'development', 'codex/work') -contains $Name) { return $false }
  if ($Name -notmatch '/' -or $Name.StartsWith('/') -or $Name.EndsWith('/')) { return $false }
  if ($Name.StartsWith('promote/') -or $Name.StartsWith('promotion/')) { return $false }
  return $true
}

# ---------------------------------------------------------------------------
# The conch as a BBS lease (AIF-195 slice C3, rulings C-a..C-o, 2026-12-11).
#
# The lock-file checks in Assert-GitReady stop two git writes at the same
# instant. The lease stops two LANDINGS from interleaving: dottalk_bbsd keeps
# one holder per repository key, a due time (TTL), a FIFO queue, and a rising
# lease number. Assert-GitReady -Conch takes it before the local checks, a
# background thread renews it every TTL/3, Assert-ConchHeld re-checks it right
# before a commit, merge or push (C-m), and Release-Conch gives it back in the
# calling script's finally. A script that dies hard frees it at its due time.
#
# Daemon down, no token, or no permission: a loud warning, a line in
# conch_fallback.log, and today's local rule only (C-j). -RequireConch stops
# instead, for unattended jobs.
#
# Who holds it: X64BASE_CONCH_MEMBER, else -ConchMember, else
# member.ai.claude.cowork (most handed landing scripts are Claude's). Never the
# owner's member: USER TOKEN on the owner would replace the owner's password.
# The token is X64BASE_CONCH_TOKEN, else <state>\tokens\<member>.token
# (USER TOKEN <member> writes it). The token is never printed.
#
# A child pwsh started by a conch holder (Sync-SetAside runs Sync-Development
# that way) inherits the lease through X64BASE_CONCH_HELD and never releases it.
# ---------------------------------------------------------------------------

$script:ConchDefaultMember = 'member.ai.claude.cowork'
$script:ConchRepoKeys = [ordered]@{
  'd:/code/ccode'         = 'git:ccode'
  'c:/x64base'            = 'git:x64base-staging'
  'd:/dev/x64base-site'   = 'git:x64base-site'
  'd:/dev/dottalkpp-lean' = 'git:dottalkpp-lean'
}

function Get-ConchStateDir {
  # Same order as bbs_token_dir() in src/cli/cmd_user.cpp (USER TOKEN writes there).
  if ($env:X64BASE_BBS_STATE) { return $env:X64BASE_BBS_STATE }
  if ($env:LOCALAPPDATA) { return (Join-Path $env:LOCALAPPDATA 'x64base/bbs') }
  return (Join-Path $HOME '.local/share/x64base/bbs')
}

function Get-ConchPort {
  $p = 0
  if ($env:DOTTALK_BBS_PORT -and [int]::TryParse($env:DOTTALK_BBS_PORT, [ref]$p) -and $p -gt 0 -and $p -lt 65536) { return $p }
  return 8765
}

function Get-ConchKeyForRepo {
  # The repository a work tree belongs to: every linked worktree of D:\code\ccode
  # maps to git:ccode (C-a: per repository in v1; keys are hierarchical for later).
  param([Parameter(Mandatory)][string]$Repo)
  if ($env:X64BASE_CONCH_KEY) { return $env:X64BASE_CONCH_KEY }
  $common = (& git -C $Repo rev-parse --path-format=absolute --git-common-dir).Trim()
  $root = Split-Path -Parent ([System.IO.Path]::GetFullPath($common))
  $norm = ($root -replace '\\', '/').TrimEnd('/').ToLowerInvariant()
  if ($script:ConchRepoKeys.Contains($norm)) { return $script:ConchRepoKeys[$norm] }
  return $null
}

function Get-ConchCallerScript {
  # The outermost script that is not this file (the landing script itself).
  $me = $PSCommandPath
  $name = 'shell'
  foreach ($f in (Get-PSCallStack)) {
    if ($f.ScriptName -and $f.ScriptName -ne $me) { $name = Split-Path -Leaf $f.ScriptName }
  }
  return $name
}

function Get-ConchSessionName {
  $script = [System.IO.Path]::GetFileNameWithoutExtension((Get-ConchCallerScript))
  $s = ('{0}-ps-{1}-{2}' -f $(if ($env:COMPUTERNAME) { $env:COMPUTERNAME } else { [System.Net.Dns]::GetHostName() }), $PID, $script)
  $s = $s -replace '[^A-Za-z0-9._:/-]', '_'
  if ($s.Length -gt 64) { $s = $s.Substring(0, 64) }
  return $s
}

function Get-ConchCredential {
  param([string]$Member)
  $m = if ($env:X64BASE_CONCH_MEMBER) { $env:X64BASE_CONCH_MEMBER } elseif ($Member) { $Member } else { $script:ConchDefaultMember }
  $src = ''; $tok = ''
  if ($env:X64BASE_CONCH_TOKEN) { $src = 'X64BASE_CONCH_TOKEN'; $tok = $env:X64BASE_CONCH_TOKEN.Trim() }
  else {
    $src = Join-Path (Get-ConchStateDir) "tokens/$m.token"
    if (Test-Path -LiteralPath $src -PathType Leaf) { $tok = (Get-Content -LiteralPath $src -Raw).Trim() }
  }
  return @{ Member = $m; Token = $tok; Source = $src; Port = (Get-ConchPort) }
}

function Invoke-ConchLine {
  # One round trip to dottalk_bbsd: connect, AUTH, CONCH <Line>, QUIT. Returns
  # Reached (the daemon answered), Error (worded for a person) and Lines.
  # Self-contained on purpose: the renew thread re-creates it from its text.
  param([Parameter(Mandatory)][string]$Line, [Parameter(Mandatory)][hashtable]$Cred, [int]$TimeoutMs = 30000)
  $res = [pscustomobject]@{ Reached = $false; Error = ''; Lines = @() }
  if (-not $Cred.Token) { $res.Error = "no token for $($Cred.Member) (looked in $($Cred.Source)); the owner writes one with USER TOKEN $($Cred.Member) (never for the owner's own member: that replaces the owner's password; set X64BASE_CONCH_MEMBER to a service member instead)"; return $res }
  if ($Cred.Token -match '\s') { $res.Error = "the token for $($Cred.Member) has spaces in it; rewrite it with USER TOKEN"; return $res }
  $client = [System.Net.Sockets.TcpClient]::new()
  try {
    try {
      if (-not $client.ConnectAsync('127.0.0.1', [int]$Cred.Port).Wait(3000) -or -not $client.Connected) { throw 'timeout' }
    } catch {
      $res.Error = "the BBS daemon is not reachable on 127.0.0.1:$($Cred.Port) (dottalk_bbsd down?)"
      return $res
    }
    $client.ReceiveTimeout = $TimeoutMs; $client.SendTimeout = $TimeoutMs
    $enc = [System.Text.UTF8Encoding]::new($false)
    $stream = $client.GetStream()
    $rd = [System.IO.StreamReader]::new($stream, $enc)
    $wr = [System.IO.StreamWriter]::new($stream, $enc)
    $wr.NewLine = "`n"; $wr.AutoFlush = $true
    $readBlock = {
      $acc = [System.Collections.Generic.List[string]]::new()
      while ($true) {
        $l = $rd.ReadLine()
        if ($null -eq $l) { return [pscustomobject]@{ Ok = $false; Lines = $acc.ToArray() } }
        if ($l -eq '.') { return [pscustomobject]@{ Ok = $true; Lines = $acc.ToArray() } }
        if ($l -eq ' .') { $l = '.' }
        $acc.Add($l)
      }
    }
    try {
      $wr.WriteLine("AUTH $($Cred.Member) $($Cred.Token)")
      $a = & $readBlock
      if (-not $a.Ok) { $res.Error = 'the daemon did not answer AUTH'; return $res }
      $res.Reached = $true
      if ($a.Lines.Count -eq 0 -or -not $a.Lines[0].StartsWith('OK')) {
        $res.Error = "AUTH as $($Cred.Member) refused ($(if ($a.Lines.Count) { $a.Lines[0] } else { 'no reply' }))"
        return $res
      }
      $wr.WriteLine("CONCH $Line")
      $b = & $readBlock
      if (-not $b.Ok) { $res.Error = 'the daemon dropped the connection during CONCH'; return $res }
      $res.Lines = $b.Lines
      try { $wr.WriteLine('QUIT') } catch { }
    } catch {
      if (-not $res.Error) { $res.Error = "talking to the daemon failed: $($_.Exception.Message)" }
    }
    return $res
  } finally {
    $client.Dispose()
  }
}

function Get-ConchField {
  param([string]$Text, [string]$Name)
  if ($Text -match "(?:^|\s)$([regex]::Escape($Name))=(\S+)") { return $Matches[1] }
  return $null
}

function Write-ConchFallback {
  param([string]$Key, [string]$Member, [string]$Why, [string]$Repo)
  $bar = '=' * 78
  Write-Warning $bar
  Write-Warning "conch: NOT TAKEN for $(if ($Key) { $Key } else { $Repo }): $Why"
  Write-Warning 'conch: continuing on the LOCAL rule only (lock files, half-done ops, branch).'
  Write-Warning 'conch: turn-taking with other sessions is OFF for this run (ruling C-j).'
  Write-Warning $bar
  try {
    $log = Join-Path (Get-ConchStateDir) 'conch_fallback.log'
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $log) | Out-Null
    $row = @((Get-Date).ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ssZ'), 'FALLBACK', $Key, $Member,
      (Get-ConchCallerScript), $Repo, ($Why -replace '[\r\n\t]', ' ')) -join "`t"
    Add-Content -LiteralPath $log -Value $row -Encoding utf8NoBOM
    Write-Warning "conch: recorded in $log"
  } catch { Write-Warning "conch: could not write the fallback log: $($_.Exception.Message)" }
  $global:X64ConchFallback = $true
}

function Start-ConchRenewer {
  param([hashtable]$State)
  if (-not (Get-Command Start-ThreadJob -ErrorAction SilentlyContinue)) {
    Write-Warning "conch: Start-ThreadJob is not available, so nothing renews the lease; it lasts $($State.Ttl) s."
    return
  }
  $every = [Math]::Max(10, [int][Math]::Floor($State.Ttl / 3))
  $State.Shared = [hashtable]::Synchronized(@{ Error = ''; Renewed = 0 })
  $State.Job = Start-ThreadJob -Name "conch-renew-$($State.Key)" -ArgumentList @(
      ${function:Invoke-ConchLine}.ToString(), $State.Cred, $State.Key, $State.Lease, $every, $State.Shared) -ScriptBlock {
    param($def, $cred, $key, $lease, $every, $shared)
    $call = [scriptblock]::Create($def)
    while ($true) {
      Start-Sleep -Seconds $every
      $r = & $call -Line "RENEW $key $lease" -Cred $cred
      $first = if ($r.Lines.Count) { $r.Lines[0] } else { '' }
      if ($first.StartsWith('OK RENEWED')) { $shared.Renewed++; continue }
      if ($r.Error -and -not $r.Reached) { continue }    # daemon briefly unreachable: try again next round
      $shared.Error = $(if ($r.Error) { $r.Error } else { $first })
      break
    }
  }
}

function Enter-Conch {
  [CmdletBinding()]
  param(
    [Parameter(Mandatory)][string]$Repo,
    [string]$Key,
    [ValidateRange(30, 3600)][int]$Ttl = 900,
    [ValidateRange(0, 86400)][int]$WaitSeconds = 1800,
    [string]$Reason,
    [string]$Member,
    [switch]$RequireConch
  )
  if (-not $Key) { $Key = Get-ConchKeyForRepo -Repo $Repo }
  if (-not $Key) {
    $why = "no conch key for this repository; pass -ConchKey or set X64BASE_CONCH_KEY (known: $(@($script:ConchRepoKeys.Values) -join ', '))"
    if ($RequireConch) { throw "STOP: $why" }
    Write-ConchFallback -Key '' -Member '' -Why $why -Repo $Repo
    return $false
  }

  # Already ours in this process: one lease, not a nested count (C-e). Re-check it.
  $st = $global:X64ConchState
  if ($st -and $st.Key -eq $Key) { Assert-ConchHeld; return $false }
  if ($st) { throw "STOP: this script already holds $($st.Key); one conch at a time." }

  $cred = Get-ConchCredential -Member $Member

  # Inherited from the parent pwsh that holds it (key|lease|member|session).
  if ($env:X64BASE_CONCH_HELD) {
    $h = $env:X64BASE_CONCH_HELD -split '\|'
    if ($h.Count -ge 4 -and $h[0] -eq $Key -and $h[2] -eq $cred.Member) {
      $global:X64ConchState = @{ Key = $Key; Lease = $h[1]; Cred = $cred; Ttl = $Ttl; Inherited = $true; Job = $null; Shared = $null }
      Write-Host "conch: $Key lease $($h[1]) inherited from the parent script ($($h[3]))."
      Assert-ConchHeld
      return $false
    }
  }

  if (-not $Reason) {
    $Reason = "$(Get-ConchCallerScript) on $Repo by $(if ($env:USERNAME) { $env:USERNAME } else { $env:USER })"
  }
  $Reason = ($Reason -replace '[\r\n]', ' ')
  if ($Reason.Length -gt 150) { $Reason = $Reason.Substring(0, 150) }
  $session = Get-ConchSessionName
  $r = Invoke-ConchLine -Line "TAKE $Key TTL $Ttl AS $session :: $Reason" -Cred $cred
  $deadline = (Get-Date).AddSeconds($WaitSeconds)
  while ($true) {
    if ($r.Error -or $r.Lines.Count -eq 0) {
      $why = if ($r.Error) { $r.Error } else { 'empty reply from the daemon' }
      if ($RequireConch) { throw "STOP: cannot take the conch $Key as $($cred.Member): $why (-RequireConch)" }
      Write-ConchFallback -Key $Key -Member $cred.Member -Why $why -Repo $Repo
      return $false
    }
    $first = $r.Lines[0]
    if ($first.StartsWith('OK GRANTED')) { break }
    if ($first.StartsWith('OK QUEUED')) {
      $ticket = Get-ConchField $first 'ticket'
      if ((Get-Date) -ge $deadline) {
        [void](Invoke-ConchLine -Line "LEAVE $Key $ticket" -Cred $cred)
        throw "STOP: waited $WaitSeconds s for the conch $Key and did not get it (holder $(Get-ConchField $first 'holder')). Left the queue. Re-run later, or ask the holder."
      }
      Write-Host "conch: $Key is held by $(Get-ConchField $first 'holder') (due in $(Get-ConchField $first 'expires_in') s); queued at position $(Get-ConchField $first 'position'), ticket $ticket. Waiting (up to $WaitSeconds s)..."
      Start-Sleep -Seconds 30
      $r = Invoke-ConchLine -Line "WAIT $Key $ticket" -Cred $cred
      if (-not $r.Error -and $r.Lines.Count -and $r.Lines[0].StartsWith('ERR NO TICKET')) {
        $r = Invoke-ConchLine -Line "TAKE $Key TTL $Ttl AS $session :: $Reason" -Cred $cred
      }
      continue
    }
    # A refusal from the daemon (no permission, unknown key, store down).
    if ($RequireConch) { throw "STOP: the daemon refused the conch $Key for $($cred.Member): $first (-RequireConch)" }
    Write-ConchFallback -Key $Key -Member $cred.Member -Why "daemon said: $first" -Repo $Repo
    return $false
  }

  $lease = Get-ConchField $first 'lease'
  $state = @{ Key = $Key; Lease = $lease; Cred = $cred; Ttl = $Ttl; Inherited = $false; Job = $null; Shared = $null; Session = $session }
  $global:X64ConchState = $state
  $env:X64BASE_CONCH_HELD = "$Key|$lease|$($cred.Member)|$session"
  Start-ConchRenewer -State $state
  Write-Host "conch: GRANTED $Key lease $lease to $($cred.Member) as $session (due in $Ttl s, renewed every $([Math]::Max(10, [int][Math]::Floor($Ttl / 3))) s)."
  Send-ConchFallbackNotes -State $state
  return $true
}

function Stop-ConchRenewer {
  param([hashtable]$State)
  if ($State -and $State.Job) {
    try { Stop-Job -Job $State.Job -ErrorAction SilentlyContinue; Remove-Job -Job $State.Job -Force -ErrorAction SilentlyContinue } catch { }
    $State.Job = $null
  }
  if ($State -and -not $State.Inherited -and $env:X64BASE_CONCH_HELD -and ($env:X64BASE_CONCH_HELD -split '\|')[0] -eq $State.Key) {
    Remove-Item Env:\X64BASE_CONCH_HELD -ErrorAction SilentlyContinue
  }
}

function Send-ConchFallbackNotes {
  # C-j / C4: landings that ran on the local rule while the daemon was unreachable go into the
  # daemon's history (SYSCONLOG event FALLBACK, CONCH LOG shows them) once a grant proves it is
  # back. A row the daemon took moves to conch_fallback_reported.log; a row it refused stays.
  param([hashtable]$State)
  $fb = Join-Path (Get-ConchStateDir) 'conch_fallback.log'
  if (-not (Test-Path -LiteralPath $fb)) { return }
  $rows = @(Get-Content -LiteralPath $fb | Where-Object { $_.Trim() })
  if ($rows.Count -eq 0) { return }
  $sent = @(); $kept = @()
  foreach ($row in $rows) {
    $f = $row -split "`t"
    $key = if ($f.Count -gt 2 -and $f[2]) { $f[2] } else { $State.Key }
    $detail = (@($f[0]) + @($f | Select-Object -Skip 3)) -join ' '
    $detail = ($detail -replace '\s+', ' ').Trim()
    if ($detail.Length -gt 150) { $detail = $detail.Substring(0, 150) }
    $r = Invoke-ConchLine -Line "NOTE $key FALLBACK :: $detail" -Cred $State.Cred
    if (-not $r.Error -and $r.Lines.Count -and $r.Lines[0].StartsWith('OK NOTED')) { $sent += $row } else { $kept += $row }
  }
  try {
    if ($sent.Count -gt 0) {
      $done = Join-Path (Split-Path -Parent $fb) 'conch_fallback_reported.log'
      Add-Content -LiteralPath $done -Value $sent -Encoding utf8NoBOM
    }
    if ($kept.Count -gt 0) { Set-Content -LiteralPath $fb -Value $kept -Encoding utf8NoBOM } else { Clear-Content -LiteralPath $fb }
  } catch { }
  Write-Host ("conch: note: {0} landing(s) ran on the local rule only while the conch was unavailable; {1} recorded in the daemon's history (CONCH LOG EVENT FALLBACK){2}." -f
    $rows.Count, $sent.Count, $(if ($kept.Count) { ", $($kept.Count) kept in $fb" } else { '' }))
}

function Assert-ConchHeld {
  # Fencing re-check (C-m): call right before git commit, merge or push.
  # Renewing is the check: the daemon refuses RENEW unless this member holds
  # this lease number, and says why (EXPIRED, BROKEN, RELEASED, NOT HOLDER).
  [CmdletBinding()] param([string]$Before = '')
  $st = $global:X64ConchState
  if (-not $st) {
    if ($global:X64ConchFallback) { Write-Host "conch: (local rule only for this run; see the warning above)$(if ($Before) { " before $Before" })" }
    return
  }
  if ($st.Shared -and $st.Shared.Error) {
    $why = $st.Shared.Error
    Stop-ConchRenewer -State $st
    $global:X64ConchState = $null
    throw "STOP: lost the conch $($st.Key) (lease $($st.Lease)): $why. Nothing more was written. TAKE it again by re-running the script."
  }
  $r = Invoke-ConchLine -Line "RENEW $($st.Key) $($st.Lease)" -Cred $st.Cred
  $first = if ($r.Lines.Count) { $r.Lines[0] } else { '' }
  if ($first.StartsWith('OK RENEWED')) {
    Write-Host "conch: still held: $($st.Key) lease $($st.Lease)$(if ($Before) { " (before $Before)" })"
    return
  }
  if ($r.Error -and -not $r.Reached) {
    Write-Warning "conch: could not re-check $($st.Key) before $(if ($Before) { $Before } else { 'this step' }): $($r.Error). The lease is still due at its last renewal; continuing."
    return
  }
  $why = if ($r.Error) { $r.Error } else { $first }
  Stop-ConchRenewer -State $st
  $global:X64ConchState = $null
  throw "STOP: lost the conch $($st.Key) (lease $($st.Lease)) before $(if ($Before) { $Before } else { 'this step' }): $why. Nothing more was written."
}

function Release-Conch {
  # Call from the script's finally. Safe to call when nothing is held, and
  # never throws: a release that fails leaves the lease to expire at its due time.
  [CmdletBinding()] param([string]$Reason = 'done')
  $st = $global:X64ConchState
  $global:X64ConchState = $null
  $global:X64ConchFallback = $false
  if (-not $st) { return }
  Stop-ConchRenewer -State $st
  if ($st.Inherited) { Write-Host "conch: $($st.Key) stays with the parent script."; return }
  try {
    $r = Invoke-ConchLine -Line "RELEASE $($st.Key) $($st.Lease) :: $($Reason -replace '[\r\n]', ' ')" -Cred $st.Cred
    $first = if ($r.Lines.Count) { $r.Lines[0] } else { $r.Error }
    if ($first -like 'OK RELEASED*') { Write-Host "conch: released $($st.Key) lease $($st.Lease) (next: $(Get-ConchField $first 'next'))." }
    else { Write-Warning "conch: release of $($st.Key) lease $($st.Lease) said: $first. It frees itself at its due time." }
  } catch {
    Write-Warning "conch: release of $($st.Key) failed: $($_.Exception.Message). It frees itself at its due time."
  }
}

function Assert-GitReady {
  [CmdletBinding()]
  param(
    [string]$Repo = 'D:\code\ccode',
    [string]$Branch = 'development',
    [ValidateRange(0, 600)][int]$WaitSeconds = 10,
    [switch]$Lane,
    [switch]$Conch,
    [string]$ConchKey,
    [ValidateRange(30, 3600)][int]$ConchTtl = 900,
    [ValidateRange(0, 86400)][int]$ConchWaitSeconds = 1800,
    [string]$ConchReason,
    [string]$ConchMember,
    [switch]$RequireConch
  )

  if (-not (Test-Path -LiteralPath $Repo)) { throw "STOP: repo folder not found: $Repo" }
  Set-Location -LiteralPath $Repo

  # 1. A work tree at all.
  $PSNativeCommandUseErrorActionPreference = $false
  $inside = (& git rev-parse --is-inside-work-tree 2>$null)
  $PSNativeCommandUseErrorActionPreference = $true
  if ($inside -ne 'true') { throw "STOP: $Repo is not a git work tree." }

  # 1b. The conch lease (AIF-195 C3), before the local checks. If a local check
  # stops the script, a lease this call took is given back at once.
  $tookConch = $false
  if ($Conch) {
    $tookConch = Enter-Conch -Repo $Repo -Key $ConchKey -Ttl $ConchTtl -WaitSeconds $ConchWaitSeconds `
      -Reason $ConchReason -Member $ConchMember -RequireConch:$RequireConch
  }
  try {

  # 2. Locks. Wait briefly for a live git to finish; never remove one ourselves.
  $lockNames = @('index.lock', 'HEAD.lock', 'config.lock', 'packed-refs.lock', "refs/heads/$Branch.lock")
  $lockPaths = @($lockNames | ForEach-Object { Get-GitReadyPath $_ } | Select-Object -Unique)
  $deadline = (Get-Date).AddSeconds($WaitSeconds)
  $announced = $false
  while ($true) {
    $present = @($lockPaths | Where-Object { Test-Path -LiteralPath $_ })
    if ($present.Count -eq 0) { break }
    if ((Get-Date) -ge $deadline) { break }
    if (-not $announced) {
      Write-Host "git: a lock file is present (git is writing?); waiting up to $WaitSeconds s: $($present -join ', ')"
      $announced = $true
    }
    Start-Sleep -Milliseconds 1000
  }
  if ($present.Count -gt 0) {
    $procs = Get-GitReadyProcesses
    $stamp = Get-Date -Format 'yyyyMMddTHHmmss'
    $lines = @('', "STOP: not ready to write: a git lock file is still present after waiting $WaitSeconds s.")
    foreach ($p in $present) {
      $fi = Get-Item -LiteralPath $p -Force
      $age = [int]((Get-Date) - $fi.LastWriteTime).TotalSeconds
      $lines += ('  {0}  ({1} bytes, last written {2:yyyy-MM-dd HH:mm:ss}, {3} s ago)' -f $p, $fi.Length, $fi.LastWriteTime, $age)
    }
    if ($procs.Count -eq 0) {
      $lines += ''
      $lines += 'It looks STALE (no git is holding it): no git process is running on this computer.'
      $lines += 'Usual cause: a cloud thread ran git over the mount and could not unlink its lock.'
      $lines += 'Move it aside (house rule: move, do not delete), then re-run this script:'
    } else {
      $lines += ''
      $lines += 'git IS running on this computer, so the lock may be live:'
      $lines += $procs
      $lines += 'Wait for it to finish (or close the program that started it) and re-run.'
      $lines += 'Only if you are sure none of those is working in this repo, move the lock aside:'
    }
    foreach ($p in $present) {
      $lines += "  Move-Item -LiteralPath '$p' -Destination '$p.stale-$stamp'"
    }
    throw ($lines -join [Environment]::NewLine)
  }

  # 3. Half-finished history operations.
  $ops = [ordered]@{
    'rebase-merge'     = 'a rebase (git rebase --continue, or --abort to abandon it)'
    'rebase-apply'     = 'a rebase or git am (git rebase --continue / git am --continue, or --abort)'
    'MERGE_HEAD'       = 'a merge (commit it, or git merge --abort)'
    'CHERRY_PICK_HEAD' = 'a cherry-pick (git cherry-pick --continue, or --abort)'
    'REVERT_HEAD'      = 'a revert (git revert --continue, or --abort)'
    'BISECT_LOG'       = 'a bisect (git bisect reset when done)'
  }
  $busy = @()
  foreach ($k in $ops.Keys) {
    if (Test-Path -LiteralPath (Get-GitReadyPath $k)) { $busy += "  $k -> $($ops[$k])" }
  }
  if ($busy.Count -gt 0) {
    throw ((@('STOP: not ready to write: a git operation is half finished in this repo:') + $busy +
      @('Find out who started it before you continue or abort it; another session may own it.')) -join [Environment]::NewLine)
  }

  # 4. Branch.
  $cur = (& git rev-parse --abbrev-ref HEAD).Trim()
  if ($cur -eq 'HEAD') { throw "STOP: HEAD is detached; expected branch '$Branch'. Run: git switch $Branch" }
  if ($cur -ne $Branch) { throw "STOP: on branch '$cur'; expected '$Branch'. Do not switch branches in a shared tree without asking who is on '$cur'." }

  # 5. Lane work: own branch, own worktree.
  if ($Lane) {
    if (-not (Test-LaneBranchName $Branch)) {
      throw "STOP: '$Branch' is not a lane branch. Use <agent>/<lane>, for example claude/aif-187-ollama-rulings (not development, main, codex/work, promote/* or promotion/*)."
    }
    $gitDir = [System.IO.Path]::GetFullPath((& git rev-parse --absolute-git-dir).Trim())
    $common = (& git rev-parse --git-common-dir).Trim()
    if (-not [System.IO.Path]::IsPathRooted($common)) { $common = Join-Path (Get-Location).Path $common }
    $common = [System.IO.Path]::GetFullPath($common)
    if ($gitDir.TrimEnd('\', '/') -eq $common.TrimEnd('\', '/')) {
      throw "STOP: $Repo is the main worktree. Lane work happens in its own linked worktree (git worktree add), never in the shared tree."
    }
  }

  } catch {
    if ($tookConch) { Release-Conch -Reason 'local check stopped the script' }
    throw
  }

  $top = (& git rev-parse --show-toplevel).Trim()
  Write-Host "git: ready: $top on $Branch; no lock files; no rebase/merge/cherry-pick in progress."
}

function Assert-StagedOnly {
  [CmdletBinding()]
  param(
    [Parameter(Mandatory)][AllowEmptyCollection()][string[]]$Allowed,
    [string]$Label = ''
  )
  $norm = { param($s) ($s -replace '\\', '/').Trim() }
  $allow = @($Allowed | ForEach-Object { & $norm $_ })
  $hdr = '--- git diff --cached --name-status' + $(if ($Label) { " ($Label)" } else { '' }) + ' ---'
  Write-Host $hdr
  $staged = @(& git -c core.quotePath=false diff --cached --name-status)
  if ($staged.Count -eq 0) { Write-Host '(nothing staged)' } else { $staged | ForEach-Object { Write-Host $_ } }
  $foreign = @()
  foreach ($line in $staged) {
    $fields = $line -split "`t"
    if ($fields.Count -lt 2) { continue }
    foreach ($path in $fields[1..($fields.Count - 1)]) {
      $p = & $norm $path
      if ($p -and ($allow -notcontains $p)) { $foreign += $p }
    }
  }
  $foreign = @($foreign | Select-Object -Unique)
  if ($foreign.Count -gt 0) {
    throw ((@("STOP: foreign paths are staged ($Label). They belong to another session; this script will not commit them:") +
      ($foreign | ForEach-Object { "  $_" }) +
      @('Leave them alone. Ask that session, or unstage only with its owner''s OK.')) -join [Environment]::NewLine)
  }
  return ,$staged
}

function Assert-CommittedOnly {
  [CmdletBinding()]
  param(
    [Parameter(Mandatory)][string]$Repo,
    [Parameter(Mandatory)][string]$Since,
    [Parameter(Mandatory)][AllowEmptyCollection()][string[]]$Allowed,
    [string]$Label = '',
    [switch]$WholeLane
  )
  $norm = { param($s) ($s -replace '\\', '/').Trim() }
  $allow = @($Allowed | ForEach-Object { & $norm $_ })
  # --no-renames lists both sides of a rename, so neither can slip through.
  $committed = @(& git -C $Repo -c core.quotePath=false diff --no-renames --name-only $Since HEAD --)
  $foreign = @($committed | Where-Object { $_ -and ($allow -notcontains (& $norm $_)) })
  $where = if ($Label) { " ($Label)" } else { '' }
  if ($foreign.Count -gt 0) {
    # The advice is written line by line: PowerShell shows a thrown message with
    # its line breaks removed, and the commands must stay copyable.
    Write-Host "Committed, but not named$where`:"
    $foreign | ForEach-Object { Write-Host "  $_" }
    if ($WholeLane) {
      Write-Host "If a path belongs to this lane, add it to -Files (or -Delete) and re-run."
      Write-Host "If not, take it out with a new commit in $Repo first."
    } else {
      Write-Host 'Another program probably staged them while the commit was being checked. To take'
      Write-Host 'the commit apart without losing any file, once no other program uses that folder:'
      Write-Host "  git -C '$Repo' reset --soft $Since"
      $foreign | ForEach-Object { Write-Host "  git -C '$Repo' restore --staged -- '$_'" }
      Write-Host 'Then run the same command again. Do NOT use -PushOnly: it would push this commit as it is.'
    }
    throw "STOP: the commit holds $($foreign.Count) path(s) that were not named$where`: $($foreign -join ', '). Not pushed; see the lines above."
  }
  Write-Host "git: committed files checked$where`: $($committed.Count) changed, none outside the named list."
}
