# The AI cost log: what each AI costs and uses

    status : draft, owner review needed
    owner  : member.derald
    date   : 2026-12-26
    lane   : AIF-189
    seed   : dottalkpp/data/scripts/metadata/SYSAICOST_SEED_v1.dts
    tool   : tools/reports/ai_costs.py
    page   : http://localhost:3000/AI/costs

Two x64 tables. `SYSAIPLAN` holds each AI's plan, price and access. `SYSAICOST` holds dated readings of what an
AI used. The owner asked for it on 2026-12-26: "keep an ongoing log in the LOCAL ai section of the
development x64base website" and "accumulate the data in an x64base schema".

## The data is private

This repository is public, so it holds the schema and the tool but never the rows. The log CSVs and
the tables live in `dottalkpp/data/metadata/reports/`, which git ignores. The page answers only a
request from the same computer, comes from the local gateway on port 3000, and is not in
`docs/reports` or the website. Do not copy a plan, a price or a reading into a tracked file.

## Adding a row

    cd D:\code\ccode
    $py12 = '.\.venv312\Scripts\python.exe'
    & $py12 .\tools\reports\ai_costs.py add --ai grok --item 'whole account' --amount 12.5 --unit pct_used --period week --source 'usage report'
    & $py12 .\tools\reports\ai_costs.py plan --ai grok --name 'Example plan' --usd 10 --renews 20270101 --access 'BBS; asks before changes'

Each command appends one line to the log and rebuilds the tables. `--no-rebuild` skips the rebuild when
several rows go in. `rebuild` builds the tables again, `check` compares them with the log, and `show`
prints the log. Nothing is edited in place: when a plan or its access changes, add a whole `plan`
row, and the page uses the newest one. An AI whose price is not known gets a `plan` row without `--usd`.

Mark a number you worked out with `--estimate`. Do not mark one that you read off a report.

## SYSAIPLAN

| Field | Type | Width | Meaning |
| --- | --- | --- | --- |
| AI | C | 20 | lower-case name: `claude`, `codex`, `grok`, `gemini`, `ollama`, `copilot_github`, `copilot_ms` |
| ON_DATE | D | - | the day it was learned or changed (YYYYMMDD in the CSV) |
| PLAN | C | 40 | the plan's name, or `not known yet` |
| USD_MONTH | N | 10,2 | US dollars a month; blank when not known, 0.00 when free |
| RENEWS | D | - | the next renewal; blank when not known or free |
| ACCESS | C | 120 | what it can reach and whether it can change things there |
| SOURCE | C | 40 | who or what said so |
| NOTE | C | 120 | a caveat |

## SYSAICOST

| Field | Type | Width | Meaning |
| --- | --- | --- | --- |
| READ_ID | C | 20 | `ai.<ON_DATE>.<number>`, given by the tool. Never reused |
| ON_DATE | D | - | the day it was read, Pacific time |
| AT_TIME | C | 5 | HH:MM, Pacific time; blank when not known |
| AI | C | 20 | as in SYSAIPLAN |
| ITEM | C | 48 | `whole account`, or the routine or chat it belongs to |
| AMOUNT | N | 14,2 | the number |
| UNIT | C | 12 | what the number counts, below |
| PERIOD | C | 8 | what it covers: `week`, `5h`, `month`, `day`, `run`, or blank |
| RESETS | C | 16 | when the allowance starts again, YYYY-MM-DD HH:MM, Pacific time |
| QUALITY | C | 8 | `measured` or `estimate` |
| SOURCE | C | 40 | the report or log it came from |
| NOTE | C | 120 | a caveat |

| Unit | Counts |
| --- | --- |
| `pct_used` | percent of the AI's allowance for that period |
| `pct_of_use` | percent of what was used, for one routine's share |
| `tokens_in` | input tokens |
| `tokens_ctx` | tokens of context that a chat carries |
| `credits` | the provider's credits |
| `usd` | US dollars |

Ask it like any table:

    SETPATH DBF metadata/reports
    USE SYSAICOST
    SQLSEL SELECT ON_DATE, AI, ITEM, AMOUNT, UNIT FROM SYSAICOST WHERE UNIT = 'pct_used' ORDER BY ON_DATE
