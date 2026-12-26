# Prior-art tables: outside sources, lesson ideas, and the links to house proofs

    status : draft, owner review needed
    owner  : member.derald
    date   : 2026-12-24
    seed   : dottalkpp/data/scripts/metadata/SYSPA_SEED_v1.dts
    tool   : tools/registries/prior_art.py

LabTalk learns from outside work and from its own proofs. These three x64 tables hold both ends and
the link between them. The proofs come up from the engine, the outside findings come down from the
literature, and a lesson idea is where they meet.

The house keeps its own records in its own engine, so this list is not a spreadsheet beside the
system. It is a small database a learner can open, and the queries below are real joins.

## How it works

1. The source is three CSV files in `dottalkpp/data/scripts/metadata/`: `SYSPASRC_IMPORT_v1.csv`,
   `SYSPAIDEA_IMPORT_v1.csv` and `SYSPALINK_IMPORT_v1.csv`. Change them by pull request.
2. `python tools/registries/prior_art.py lint` checks them. It needs no engine.
3. `python tools/registries/prior_art.py rebuild` builds the tables with the engine.
4. `python tools/registries/prior_art.py check` reads the tables back through SQLSEL and compares
   them with the CSVs.

The tables land in `dottalkpp/data/metadata/reports/`, which git ignores, so no binary file is
committed. The rebuild and read-back code is the house queue's (`tools/git/queue_core.py`).

Types: C = character, N = whole number, D = date, M = memo.

## SYSPASRC -- one row per outside source

| Field | Type | Width | Meaning |
| --- | --- | --- | --- |
| SRC_ID | C | 40 | `src.<first author><year>`, or a short name when there is no author. Never reused |
| KIND | C | 10 | study, review, tool, method, practice, policy or essay |
| PYEAR | N | 4 | year published; blank when the page states none |
| AUTHORS | C | 200 | authors, accents dropped (the tables are ASCII) |
| TITLE | C | 160 | title as published, accents dropped |
| VENUE | C | 100 | journal, conference or site |
| URL | C | 200 | the page that was opened |
| READ_LVL | C | 8 | how much was read; codes below |
| READ_ON | D | - | the day it was opened (YYYYMMDD in the CSV) |
| EVIDENCE | C | 160 | sample, method and limits, in one line |
| FINDING | M | - | what it found; blank only when READ_LVL is none |
| USE_HERE | M | - | the one use it has in LabTalk |

READ_LVL: `full`, `most`, `part`, `abstract` (only the abstract), `summary` (someone else's or a
machine's summary, not the text) and `none` (not opened). An abstract supports less than a paper.
Where the first collection did not record how much of a tool or practice page was read, the row says
`part`.

## SYSPAIDEA -- one row per lesson idea

| Field | Type | Width | Meaning |
| --- | --- | --- | --- |
| IDEA_ID | C | 48 | `idea.<name>`. Never reused |
| AUDIENCE | C | 8 | student or career |
| STATE | C | 10 | idea (not written), fold (goes into an existing lesson) or registered |
| LESSON_ID | C | 80 | the lesson in `labtalk/registries/lessons.d`; blank while it is an idea |
| TITLE | C | 100 | working title |
| BASIS | C | 80 | the computing fundamental it teaches |
| PROBLEM | C | 160 | the modern problem that fundamental solves here |
| NEXT_STEP | C | 160 | what to do next |

STATE says where the idea is, not how good the lesson is. The lesson's own state stays in
`lessons.d`, and the proof's own state stays in `proofs.d`. Neither is copied here.

## SYSPALINK -- one row per link from an idea

| Field | Type | Width | Meaning |
| --- | --- | --- | --- |
| IDEA_ID | C | 48 | the idea |
| REF_KIND | C | 8 | source or proof |
| REF_ID | C | 64 | a SYSPASRC SRC_ID, or a proof id from `labtalk/registries/proofs.d` |
| ROLE | C | 8 | what the reference does for the idea; codes below |
| WHY | C | 160 | the reason, in one line |

ROLE: `shows` (a house proof of the behavior), `method` (where the technique comes from), `teaching`
(evidence about how people learn), `context` (why the problem matters) and `contrary` (it points the
other way). An idea with no `contrary` row has not been shown to be safe: most were not searched for one.

A registered lesson must already cite every proof linked here, or `lint` fails. The lesson record
stays the authority.

## Read it

Open the tables (from the data folder, after a rebuild):

    SETPATH DBF metadata/reports
    SELECT 0
    USE SYSPALINK
    SELECT 1
    USE SYSPASRC

What points the other way:

    SQLSEL SELECT IDEA_ID, REF_ID, WHY FROM SYSPALINK WHERE ROLE = 'contrary'

What stands behind one lesson:

    SQLSEL SELECT SYSPASRC.SRC_ID, SYSPASRC.READ_LVL, SYSPALINK.WHY FROM SYSPALINK JOIN SYSPASRC ON SYSPALINK.REF_ID = SYSPASRC.SRC_ID WHERE SYSPALINK.IDEA_ID = 'idea.what_goes_next'

Sources no lesson idea uses yet:

    SQLSEL SELECT SYSPASRC.SRC_ID FROM SYSPASRC LEFT JOIN SYSPALINK ON SYSPASRC.SRC_ID = SYSPALINK.REF_ID WHERE SYSPALINK.IDEA_ID IS NULL

REF_ID is as wide as `SYSPROOF.PKEY`, so where the portal tables are loaded
(`tools/tracking/load_tracking_tables.dts`) an idea joins to its proof's label and state.

## What these tables do not say

- Nobody but Claude has reviewed the sources. This is a collection, not the reviewed bibliography
  the research agenda asks for.
- A house proof shows what the software did. An outside study shows what others found. Neither shows
  that a learner learned something here. No row records learner evidence, because there is none yet.
- Constructionism, literate programming and notebooks, explainable systems, and end-user programming
  have a first set of sources since 2026-12-26. It is a start, not a survey: most of those rows are
  `summary`, which here means Claude asked a small model questions about the text and did not read the
  text itself. Open the paper before quoting it.
