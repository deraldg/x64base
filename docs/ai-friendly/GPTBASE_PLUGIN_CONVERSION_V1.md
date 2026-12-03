# GPTbase: custom GPT to plugin conversion, and Codex install (v1)

Owner: `member.derald`
Author: `member.ai.claude.cowork` (2026-12-03)
Related: `GPTBASE_BUNDLE_MANIFEST_V1.md` (the knowledge bundle), `AI_ROLES_TAXONOMY_V1.md`
(GPTbase = advisor: influence, no authority).

## 1. What happened

OpenAI migrated custom GPTs into **plugins**. ChatGPT and Codex now share one plugin format.
The GPTbase custom GPT (`https://chatgpt.com/g/g-6a62abde21ec8191921b3ecf2b1538dd-gptbase`)
was migrated automatically and is installed in ChatGPT at
`https://chatgpt.com/plugins/plugin_27c30f5033e88191b053aac4e23d1765`, where the page says
"Your plugin was successfully migrated".

On that page: version `0.12.1+bundle.431f82958bd79e2d49af0e3fb8e08b02`, Developer Tools
category, capabilities `skills`, 1 skill. The page's `...` menu has **Download ZIP**, **Edit**
and **Uninstall**. **Edit plugin** reopens the editor.

## 2. What the migration produced (ZIP contents, 2026-12-03)

```
plugin.json                                  portable manifest ($schema agent-plugins.org 1.0.0)
assets/gpt-icon.jpg                          the GPT's avatar (logo + composerIcon)
skills/instructions/SKILL.md                 the GPT's Instructions, verbatim, as one skill
skills/instructions/agents/openai.yaml       display name, default prompt, short description
skills/instructions/lookup/knowledge-index.json   maps the GPT's uploaded Knowledge names to files
skills/instructions/references/GPTbase_GITHUB_ACTION_SETUP.md   uploaded Knowledge file 1
skills/instructions/references/GPTbase_SETUP_AND_TESTS.md       uploaded Knowledge file 2
```

Field mapping, GPT to plugin:

| Custom GPT | Plugin |
| --- | --- |
| Name, description | `plugin.json` `name` (an id: `gpt-78a1ea33326a4ef116c89a39296b0ff6`), `description`, `extensions.com.openai.interface.displayName` / `shortDescription` / `longDescription` |
| Avatar | `assets/gpt-icon.jpg` |
| Conversation starters | `interface.defaultPrompt` (3 entries) |
| Instructions | `skills/instructions/SKILL.md` body |
| Knowledge uploads | `skills/instructions/references/*` plus `lookup/knowledge-index.json` |

## 3. What the migration did NOT carry

1. **The GitHub Action** (OpenAPI schema plus bearer PAT for read-only `deraldg/x64base`). Plugins
   declare `skills` only. The setup doc came across as a reference, but no tool did. Live repo
   access now comes from a GitHub plugin or connector, not from the GPT action. The PAT does not
   travel, which is the correct outcome.
2. **Web Search** as a GPT capability toggle. The host decides whether search is available.
3. **The knowledge bundle** (`docs/ai-friendly/gptbase_bundle_v1/`, built by
   `tools/fullstack_docs/build_gptbase_bundle.py`). The GPT had only the two setup docs uploaded, so
   only those two came across. The SKILL.md still says "see the uploaded glossary", which points at
   nothing. This is an open gap; see section 7.

## 4. The repo copy and what was changed

Repo copy, kept as documentation (not wired into any host): `tools/ai_plugins/`.

```
tools/ai_plugins/.agents/plugins/marketplace.json   local marketplace "x64base-local"
tools/ai_plugins/gptbase/plugin.json
tools/ai_plugins/gptbase/assets/gpt-icon.jpg
tools/ai_plugins/gptbase/skills/gptbase/{SKILL.md, agents/, lookup/, references/}
```

Changes from the ZIP (everything else is byte-for-byte):

- `plugin.json` `name`: `gpt-78a1ea...` -> `gptbase` (stable kebab-case id; hosts use it as the
  namespace, so the skill appears as `gptbase:gptbase`).
- Skill folder and `name`: `instructions` -> `gptbase`.
- Skill `description`: the migrated one said "use whenever this plugin is invoked", which gives
  Codex no trigger. It now says when to use GPTbase, and routes local-checkout work to `xai-base` /
  `x64base`. This matters because the body says "You do not have this local access", which is
  true in ChatGPT and false in Codex on Grimwood. **The body is unchanged** (apart from the ASCII normalization below).
- `agents/openai.yaml` `short_description`: the migration cut it off at "direct technical an";
  rewritten in full.
- ASCII normalization: `SKILL.md` and both `references/*.md` were run through
  `tools/staging/ascii_normalize.py --apply` (em dash -> `--`, arrow -> `->`) to meet the repo's
  ASCII rule. Apart from that, the text matches ChatGPT's export.

## 5. Install for Codex (done, then REMOVED 2026-12-03)

**Status: not installed.** The entries below were added to Grimwood's `~/.codex/config.toml`
on 2026-12-03 and removed the same day at the owner's request, before Codex was restarted, so
Codex never loaded the plugin. `config.toml` matches its pre-change backup byte for byte. The
ChatGPT-side plugin (section 1) is the live copy and was left untouched. `tools/ai_plugins/` is
kept as a record and a ready-to-wire copy. The recipe below is how to wire it back in if wanted.


Codex reads local marketplaces from `~/.codex/config.toml`. This uses the same pattern as the
existing `claude-cowork` marketplace entry. Backup: `config.toml.bak-20261203-gptbase`.

```toml
[marketplaces.x64base-local]
source_type = "local"
source = '\\?\D:\code\ccode\tools\ai_plugins'

[plugins."gptbase@x64base-local"]
enabled = true
```

Then **restart Codex** (app or CLI). Check: `/plugins` in the CLI, or the Plugins tab in the app,
lists **GPTbase** under "x64base (local)". Codex copies the plugin into
`~/.codex/plugins/cache/x64base-local/gptbase/<version>/` and loads it from there.

To uninstall: delete the two TOML tables (or set `enabled = false`), then restart.

Note: the ChatGPT-side install (section 1) is separate from this one. If Codex later also lists the
ChatGPT copy from your account, keep one. The repo copy is the one with the fixed trigger.

## 6. Updating

1. Edit the GPT, or the plugin via **Edit plugin** on chatgpt.com, **or** edit
   `tools/ai_plugins/gptbase/` directly. Pick one as the authority. Recommended: the repo copy,
   with chatgpt.com re-synced from it, because the repo copy is versioned and reviewed.
2. Bump `version` in `plugin.json` so the Codex cache refreshes, then restart Codex.
3. To pull a fresh ChatGPT export: page `...` -> **Download ZIP**, then re-apply the section 4 changes.

## 7. Open items

- **Claude side:** the useful GPTbase rules (canonical URLs, connector-first reads, the
  `main` rule for published-usage questions) were proposed as edits to the claude.ai
  `frontdoor` skill on 2026-12-03, rather than loading GPTbase as a separate Claude skill.

- **Bundle gap:** decide whether `gptbase_bundle_v1/00..06` should ship as `references/` in the
  plugin (the bundle manifest's intent: derived, public-safe). If so, have
  `build_gptbase_bundle.py` emit into `tools/ai_plugins/gptbase/skills/gptbase/references/` and
  update `knowledge-index.json`. This is a scope change and needs an owner ruling.
- **Publishing:** workspace or public publishing goes through chatgpt.com/plugins (Personal ->
  `...` -> Publish) or the OpenAI submission portal. Not done; needs an owner decision.

## Sources

- OpenAI, "Package your plugin": https://developers.openai.com/plugins/build/plugins.md
- OpenAI, Codex plugins build guide: https://developers.openai.com/codex/plugins/build/
