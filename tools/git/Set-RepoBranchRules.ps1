# @dottalk.file v1
# subsystem: coordination
# layer: helper
# owns: the GitHub side of the branch-and-PR workflow: merge-method settings and the pull-request-only rulesets on development, main and the site branch
# project: project.x64base.runtime
# lane: AIF-082
# owner: member.derald
# status: candidate
# entry: pwsh -NoProfile -File tools/git/Set-RepoBranchRules.ps1 -Step settings -DryRun
# invoked_by: the owner (repository settings need the owner's own gh login)
<#
.SYNOPSIS
  Apply the GitHub settings ruled on 2026-12-10 (branch-and-PR workflow,
  docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md), one step at a time.

.DESCRIPTION
  -Step settings     P4 + P7: merge commits only (squash and rebase off),
                     delete a PR's branch automatically after merge.
  -Step development  P3: ruleset "development: pull request only (AI lanes
                     work on branches)" -- no deletion, no force push, PR
                     required, 0 approvals, merge commits only, no bypass.
                     Run AFTER the tooling PR has merged: from then on no one,
                     the owner included, can push development directly.
  -Step main         The same ruleset on main. Run AFTER PROMOTION_PROCESS.md
                     section 5 says promotion goes through a promote/* PR.
  -Step site         The same ruleset on the x64base.com source branch, plus:
                     its site-checks job must be green, and the PR must contain
                     the branch's newest commit. So GitHub itself refuses to
                     merge a second site PR until it is refreshed (Update
                     branch). Owner "yea" 2026-12-22; the order itself is
                     .\PR-Queue.ps1.
  -Step show         Print the current settings and rulesets. Changes nothing.

  Every step prints what it will send and does nothing with -DryRun. A step
  that finds its ruleset already present stops instead of adding a second one.
  Undo: gh api -X DELETE repos/deraldg/x64base/rulesets/<id>.
  Needs gh logged in as the repository owner (cloud threads are refused
  settings writes by their proxy).
#>
[CmdletBinding()]
param(
  [Parameter(Mandatory)][ValidateSet('show', 'settings', 'development', 'main', 'site')][string]$Step,
  [string]$RepoSlug = 'deraldg/x64base',
  [switch]$DryRun
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GH_PAGER = 'cat'
if (-not (Get-Command gh -ErrorAction SilentlyContinue)) { throw 'STOP: gh is not installed or not on PATH.' }

function Show-State {
  gh api "repos/$RepoSlug" --jq '{allow_merge_commit, allow_squash_merge, allow_rebase_merge, delete_branch_on_merge}'
  gh api "repos/$RepoSlug/rulesets" --jq '.[] | "\(.id)  \(.enforcement)  \(.name)"'
}

if ($Step -eq 'show') { Show-State; return }

if ($Step -eq 'settings') {
  $fields = @('-F', 'allow_merge_commit=true', '-F', 'allow_squash_merge=false',
              '-F', 'allow_rebase_merge=false', '-F', 'delete_branch_on_merge=true')
  Write-Host "PATCH repos/$RepoSlug $($fields -join ' ')"
  if ($DryRun) { Write-Host 'DRY RUN OK: nothing sent.'; Show-State; return }
  gh api -X PATCH "repos/$RepoSlug" @fields --jq '{allow_merge_commit, allow_squash_merge, allow_rebase_merge, delete_branch_on_merge}'
  return
}

$target = if ($Step -eq 'site') { 'claude/project-thread-s6mew5' } else { $Step }
$name = "${target}: pull request only (AI lanes work on branches)"
$existing = @(gh api "repos/$RepoSlug/rulesets" --jq ".[] | select(.name == `"$name`") | .id")
if ($existing.Count -gt 0 -and $existing[0]) { throw "STOP: ruleset '$name' already exists (id $($existing[0])). Nothing sent." }

$body = [ordered]@{
  name          = $name
  target        = 'branch'
  enforcement   = 'active'
  bypass_actors = @()
  conditions    = @{ ref_name = @{ include = @("refs/heads/$target"); exclude = @() } }
  rules         = @(
    @{ type = 'deletion' },
    @{ type = 'non_fast_forward' },
    @{ type = 'pull_request'; parameters = [ordered]@{
        required_approving_review_count   = 0
        dismiss_stale_reviews_on_push     = $false
        require_code_owner_review         = $false
        require_last_push_approval        = $false
        required_review_thread_resolution = $false
        allowed_merge_methods             = @('merge')
      } }
  )
}
if ($Step -eq 'site') {
  $body.rules += @{ type = 'required_status_checks'; parameters = [ordered]@{
      strict_required_status_checks_policy = $true
      do_not_enforce_on_create             = $false
      required_status_checks               = @(@{ context = 'build and contract checks' })
    } }
}
$json = $body | ConvertTo-Json -Depth 8
$file = Join-Path ([System.IO.Path]::GetTempPath()) "ruleset_$Step.json"
Set-Content -LiteralPath $file -Value $json -Encoding utf8NoBOM
Write-Host "POST repos/$RepoSlug/rulesets"
Write-Host $json
if ($DryRun) { Write-Host 'DRY RUN OK: nothing sent.'; return }
gh api -X POST "repos/$RepoSlug/rulesets" --input $file --jq '"created ruleset \(.id): \(.name) [\(.enforcement)]"'
