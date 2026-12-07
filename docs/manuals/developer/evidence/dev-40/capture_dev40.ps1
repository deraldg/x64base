# Captures dev-40 (Gates, Hooks and Scheduled Jobs) evidence. READ-ONLY.
# Each .console.txt starts with the exact command(s). Nothing here stages,
# commits, installs a hook, registers/starts/stops a task, posts or mails.
# Writes only into the evidence directory.
param([string]$Out = 'docs/manuals/developer/evidence/dev-40', [string]$Suffix = '')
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

# --- 1. hooks actually installed (read only) -----------------------------------
Cap 'hooks_installed' @(
  'git config --get core.hooksPath; "core.hooksPath unset -> hooks dir is .git/hooks (exit 1 above means unset)"',
  'Get-ChildItem .git/hooks -File | Where-Object { $_.Name -notlike "*.sample" } | ForEach-Object { "{0,-28} {1,6} {2}" -f $_.Name, $_.Length, $_.LastWriteTime.ToString("s") }',
  'Get-Content .git/hooks/pre-commit',
  'Get-Content .git/hooks/pre-push',
  'Get-Content .git/hooks/pre-push.x64base-preserved',
  'git ls-files | Select-String -Pattern "(^|/)(\.githooks|hooks)/" | Measure-Object | ForEach-Object { "tracked hook paths: " + $_.Count }'
)

# --- 2. gates in check mode ----------------------------------------------------
Cap 'repository_role_guard' @(
  '& $py12 tools/staging/repository_role_guard.py'
)
# The whole gate is run ONLY against an empty staged index: with staged paths it
# would also run the (untracked) fullstack test suite, which is not read-only.
Cap 'prepush_gate_empty_index' @(
  '$n = @(git diff --cached --name-only).Count; "staged paths: $n"; if ($n -eq 0) { & $py12 tools/staging/prepush_gate.py } else { "SKIPPED: index not empty" }'
)
Cap 'aif_collision_gate'        @('& $py12 tools/coordination/aif_collision_gate.py --root .')
Cap 'audit_trail'               @('& $py12 labtalk/ai_portal/audit_trail.py --repo-root .')
Cap 'portal_feed_checks'        @(
  '& $py12 labtalk/ai_portal/validate_portal_feeds.py',
  '& $py12 labtalk/ai_portal/validate_portal_assertions.py',
  '& $py12 labtalk/ai_portal/build_portal_feed_status.py --check'
)
Cap 'normalization_guards'      @(
  '& $py12 tools/fullstack_docs/refcheck_v1.py --root .',
  '& $py12 tools/fullstack_docs/normcheck_v1.py .',
  '& $py12 tools/fullstack_docs/edrefcheck_v1.py --root .'
)
Cap 'check_house_style'         @('& $py12 tools/staging/check_house_style.py')
Cap 'check_version_coherence'   @('& $py12 tools/staging/check_version_coherence.py')
Cap 'check_mandatory_tracked'   @('& $py12 labtalk/ai_portal/check_mandatory_tracked.py')
Cap 'check_session_log_row'     @('& $py12 tools/coordination/check_session_log_row.py')
Cap 'check_cited_paths'         @('& $py12 tools/staging/check_cited_paths.py')
Cap 'check_header_reachability' @('& $py12 tools/staging/check_header_reachability.py')
Cap 'check_field_write_callers' @('& $py12 tools/staging/check_field_write_callers.py')
Cap 'check_append_callers'      @('& $py12 tools/staging/check_append_callers.py')
Cap 'check_memo_slot_predicate' @('& $py12 tools/staging/check_memo_slot_predicate.py')
Cap 'check_row_dates'           @('& $py12 tools/staging/check_row_dates.py')
Cap 'check_soak_evidence'       @('& $py12 tools/staging/check_soak_evidence.py')
Cap 'check_site_artifacts'      @('& $py12 tools/staging/check_site_artifacts.py')
Cap 'check_manual_link_integrity' @('& $py12 tools/staging/check_manual_link_integrity.py')
Cap 'check_seed_budget'         @('& $py12 tools/staging/check_seed_budget.py')
Cap 'check_progress_authority_age_UNTRACKED' @('& $py12 tools/staging/check_progress_authority_age.py')
Cap 'check_open_items'          @(
  '& $py12 tools/coordination/check_open_items.py',
  '& $py12 tools/coordination/check_open_items.py --all'
)
Cap 'r_collision_gate'          @('& $py12 tools/coordination/r_collision_gate.py')
Cap 'check_aif_claimed'         @('& $py12 tools/coordination/check_aif_claimed.py')
Cap 'check_ai_orthogonality'    @('& $py12 tools/staging/check_ai_orthogonality.py')
Cap 'generate_public_manifest_check' @('& $py12 tools/staging/generate_public_manifest.py --check')
Cap 'check_sandbox_git_guard'   @('& $py12 tools/staging/check_sandbox_git_guard.py --lock-only')
Cap 'tier0_state_check'         @('& $py12 labtalk/ai_portal/generate_tier0_state.py --check')
Cap 'run_gates_advisory'        @('& $py12 tools/gates/run_gates.py --advisory')

# --- 3. jobs ---------------------------------------------------------------------
$tasks = 'DotTalkBBSD','DotTalkDailyReports','DotTalkWeeklyContractAudit','AFB-Ollama-Startup','DotTalkBBSMail','DotTalkpp Essential Backup'
Cap 'scheduled_tasks' @(
  'Get-ScheduledTask | Where-Object { $_.TaskName -match "DotTalk|x64base|AFB|bbs" } | ForEach-Object { $i = $_ | Get-ScheduledTaskInfo; "{0} | state={1} | lastRun={2} | lastResult=0x{3:X} | nextRun={4} | runLevel={5} | logon={6}" -f $_.TaskName, $_.State, $i.LastRunTime.ToString("s"), $i.LastTaskResult, $(if ($i.NextRunTime) { $i.NextRunTime.ToString("s") } else { "-" }), $_.Principal.RunLevel, $_.Principal.LogonType }',
  ('foreach ($n in "' + ($tasks -join '","') + '") { $t = Get-ScheduledTask -TaskName $n -ErrorAction SilentlyContinue; if (-not $t) { "$n : NOT REGISTERED on this host"; continue }; "$n :"; foreach ($tr in $t.Triggers) { "  trigger " + $tr.CimClass.CimClassName + " start=" + $tr.StartBoundary + " days=" + $tr.DaysOfWeek }; foreach ($a in $t.Actions) { "  action  " + $a.Execute + " " + $a.Arguments + " [wd=" + $a.WorkingDirectory + "]" } }')
)
foreach ($n in 'DotTalkBBSD','DotTalkDailyReports','DotTalkWeeklyContractAudit','AFB-Ollama-Startup') {
    $x = Export-ScheduledTask -TaskName $n
    $hdr = "<!-- captured $(Get-Date -Format s) on Windows host; PS> Export-ScheduledTask -TaskName '$n'; Author/UserId/SID redacted -->"
    $x = $x -replace '<Author>[^<]*</Author>', '<Author><REDACTED></Author>'
    $x = $x -replace '<UserId>[^<]*</UserId>', '<UserId><REDACTED></UserId>'
    Set-Content -LiteralPath (Join-Path $Out "task_$n$Suffix.xml") -Value (Redact ($hdr + "`n" + $x)) -Encoding utf8NoBOM
}
Cap 'task_registrars' @(
  'git grep -n -E "Register-ScheduledTask|schtasks" -- "*.ps1" "*.py" "*.cmd" "*.bat"',
  'git grep -n -E "DotTalkBBSD|DotTalkDailyReports|DotTalkWeeklyContractAudit|DotTalkBBSMail|AFB-Ollama-Startup" -- "*.ps1" "*.py" | Select-Object -First 30',
  'Get-ChildItem D:\code -File -Filter "register-*.ps1" | ForEach-Object { "{0} (outside the repository, untracked)" -f $_.FullName }'
)
Cap 'weekly_audit_reportonly' @(
  ('& $py12 tools/reports/build_contract_change_audit.py --no-drift --out-md ' + "$Out/contract_change_audit_reportonly$Suffix.md")
)
Cap 'workflow_triggers' @(
  'foreach ($f in Get-ChildItem .github/workflows -File) { "== " + $f.Name; $in = $false; foreach ($l in Get-Content $f.FullName) { if ($l -match "^on:") { $in = $true; $l; continue }; if ($in) { if ($l -match "^\S") { break }; $l } } }'
)

# --- 4. anchor -------------------------------------------------------------------
Cap 'anchor_gates_and_jobs' @(
  'Select-String -Path docs/manuals/anchors/manual_generation_anchor_map_v1.csv -Pattern "ANCHOR-GATES-AND-JOBS" | ForEach-Object { "{0}: {1}" -f $_.LineNumber, $_.Line }'
)
