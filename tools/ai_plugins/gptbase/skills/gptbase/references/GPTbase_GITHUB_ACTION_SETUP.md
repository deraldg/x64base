# GPTbase -- GitHub Action setup (live, read-only repo access)

Gives GPTbase a reliable, deterministic pipe to `deraldg/x64base` (commits, files,
branches, issues, PRs) instead of relying on web browsing. Schema:
`GPTbase_GITHUB_ACTION.openapi.yaml`.

## 1. Create a read-only fine-grained token
GitHub -> **Settings -> Developer settings -> Personal access tokens -> Fine-grained tokens ->
Generate new token**.
- **Resource owner:** deraldg
- **Repository access:** *Only select repositories* -> `deraldg/x64base` (do **not** grant all repos)
- **Repository permissions (read-only):**
  - **Contents: Read-only** (required -- files + commits)
  - **Metadata: Read-only** (auto-added, required)
  - **Issues: Read-only** (only if you want `listIssues`)
  - **Pull requests: Read-only** (only if you want `listPullRequests`)
  - leave everything else **No access**
- **Expiration:** set one (e.g. 90 days) and rotate.
- Generate and copy the token (starts with `github_pat_...`). You won't see it again.

Least privilege matters: this token can only *read* one repo. Even so, treat it like a
secret -- see the safety note below.

## 2. Add the Action to the GPT
Edit GPT -> **Configure -> Actions -> Create new action**.
1. **Schema:** paste the full contents of `GPTbase_GITHUB_ACTION.openapi.yaml`.
2. **Authentication:** choose **API Key** -> **Auth Type: Bearer** -> paste the token.
   (The token is stored server-side by ChatGPT and injected as
   `Authorization: Bearer <token>`; it is not shown to end users.)
3. Save. You should see 5 operations register:
   `listCommits`, `getFileContents`, `listBranches`, `listIssues`, `listPullRequests`.
   (Drop the issues/pulls paths from the schema if you didn't grant those permissions.)

## 3. What GPTbase can now do
- `listCommits(sha=development)` -- newest commits, or `path=` to see a file's history.
- `getFileContents(path=..., ref=development)` -- read any file at a branch/commit. Files come
  back **base64-encoded** in `content`; the model decodes it. (For big files, browsing the
  `raw.githubusercontent.com` URL is still fine.)
- `listBranches` -- confirm `main` vs `development` head SHAs.
- `listIssues` / `listPullRequests` -- live issue/PR state.

The Instructions already tell it to prefer the Action for live data when connected, and to
name the branch/commit it used.

## 4. Test prompts (Preview)
- "Using the GitHub action, list the 5 newest commits on `development`."
- "Fetch `docs/agents/CURRENT_TARGET.md` from `development` and summarize the active objective."
- "What are the head SHAs of `main` and `development` right now?"
- "List open pull requests against `main`." (only if PRs=read granted)

## 5. Safety notes
- **Keep the GPT private, or share it read-carefully.** The token isn't exposed to users, but
  a public GPT that can read your repo is still a wider surface -- a private/link-shared GPT is
  safer for a token-backed action.
- **Rotate** the token on its expiry; regenerate and re-paste into the Action.
- **Read-only only.** Never grant write/admin scopes -- GPTbase advises, it doesn't push.
- If you revoke the token, the Action simply stops working; nothing else breaks.

## 6. Maintenance
- The Action needs no upkeep beyond token rotation.
- Because it reads live, "new work" is visible as soon as it's pushed to `development` -- no
  re-upload of Knowledge files needed. Refresh the uploaded Knowledge only when the vocabulary,
  branch model, or doc layout changes.
