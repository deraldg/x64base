---
name: "labtalk"
description: "Use for LabTalk / Laboratory Campus teaching work: writing, reviewing or planning lessons, labs, proofs, datasets, cases or campus pages, or asking how they fit x64base."
---

# labtalk -- the teaching side of x64base

This file carries how to do and judge the educational work. It holds no counts,
versions or lane states: those move, so read the registry. Paths are relative to
the `deraldg/x64base` tree, branch `development`, unless they start with `/`,
which means a page on x64base.com.

## 0. Which skill

| The question is about | Use |
| --- | --- |
| a lesson, lab, proof, dataset, case, campus page, or what to teach next | this skill |
| status or design of the engine, with no tree mounted | `frontdoor` |
| which table is authoritative, or whether a mutation landed | `x64base` |
| your BBS member, the conch, landing a commit by PR | `xconnect` |
| boards, the BBS daemon, CHAT, the house model server | `xbbs` |

An older checkout can lag GitHub `development`. Say which one you read, and the
commit if you have it.

## 1. The thesis the lessons serve

In the owner's words: "we are building from the ground-up and the top-down until
we bridge, in a co-development sdlc that includes dev-doc-tst."

Home: `docs/ai-friendly/ENTITY_LIFECYCLE_AND_THE_BRIDGE_V1.md`. Its labels are
easy to get backwards:

- **Build up** is solid and declared: names, contracts, schemas. It answers
  "what is this supposed to be?"
- **Build down** is empirical: transcripts, measured rows, real bytes. It
  answers "does it actually do that?"
- **The span** reconciles the two. Its defects are usually two artifacts that are
  each fine alone and disagree about one fact.

Neither direction outranks the other. Development, documentation and testing move
together, so a feature, a bug and a doc fix can each become a lesson.

Lesson theme, also the owner's: "using computer fundamentals to solve modern
problems." Name the fundamental and the modern problem it solves (dependency order
and a pull-request queue; a lease and several AI agents sharing one repository).

Learner's version (`/about/mission-vision`): "Everything is data. Everything can
become a lesson. Everything important should be inspectable."

## 2. Boundaries

- **LabTalk is a consumer layer.** It teaches runtime behaviour and never defines
  it. Runtime proves, source defines, HELP explains, reviewed pages teach.
  `labtalk/REPO_BOUNDARIES_LABTALK_CONSUMER_v1.md`.
- **It is not about grading** (owner ruling, AIF-194). LMS and LTI work sits above
  the engine. Read `/docs/labtalk/lms-connectors` before describing what is
  read-only, what sends, and what is sandbox only.
- **Software evidence is not learning evidence.** A passing transcript shows the
  lesson runs, not that anyone learned. Do not claim learning gains; no learner
  study has been published (`/docs/labtalk/academic-start`). Studies with people
  need consent and review first.
- **"Building" on the campus is only a display label** (owner ruling). Do not build
  rooms, nesting or a hierarchy on it.
- **People in teaching data are fictional.** No real student or account data in a
  lesson, proof or screenshot.
- **Learners read the tree.** Lesson code and sample data must be good practice;
  label an unavoidable shortcut (AIF-037).
- Public wording: "experimental 64-bit DBF-style architecture". Never "first" or
  "only 64-bit xBase", never "production-ready FoxPro replacement".

## 3. Before you write anything

1. Search the registries for the idea: `labtalk/registries/` holds lessons, labs,
   proofs, datasets, concepts, apps, campus buildings and the portal. Vary the
   words. The project often already has it.
2. Read the nearest existing lesson as a model.
   - Engine lesson: `labtalk/lessons/student/records_fields_tables_v0.md`
   - Fundamentals lesson: `labtalk/lessons/student/what_goes_next_v0.md`
3. Name the reader: student, self-learner, instructor, developer, maintainer.
4. Find the proof. If none exists, the work starts with a run, not with prose.

## 4. Lessons

The chain: concept, app, dataset, command, proof, case, lesson. The section
template is in `labtalk/lessons/README.md`.

**Student lesson.** It must answer all seven:

1. What concept is this teaching?
2. Which app, lab, command or dataset is used?
3. What does the student do?
4. What should they observe?
5. What proof shows it is grounded?
6. What is the safety or mutation warning?
7. What is still draft, simulated or planned?

**Career lesson.** It comes from building the system: what happened, what hid it,
how it was found, the rule, and where the rule stops. Keep the embarrassing parts;
they are the lesson. See `/docs/labtalk/career-lessons`.

Craft rules:

- First exposure is read-only. Mutation comes later, on disposable data.
- Run every step yourself and paste what it printed. Never write an expected
  result because it looks right.
- State the platform and date of the run. A Linux run does not prove Windows.
- Say where a comparison stops being true.
- Show an idea by showing its absence when you can ("demonstrated negation").
- Use RelTalk and SQLsel together to contrast following a relation from a cursor
  with asking a set question. They answer different questions.
- If only part of a lesson is covered by its proof, say which part.
- Label simulations and unreviewed history as such.

Lesson statuses: `idea`, `draft`, `proof_linked`, `student_ready_pending`,
`student_ready`. You may write drafts. Only owner review plus a learner who did
not write the lesson earns `student_ready`.

## 5. Proofs

The states are declared at the top of `labtalk/registries/proofs.yaml`. Use those
words, not new ones. A thing can hold several states, and it may never claim one it
has not reached: "I read the source" is `source_defined`, "I ran it and saw X" is
`runtime_observed`.

A good proof record says:

- what was run, where, on which date, and the return code
- the saved transcript under `labtalk/proofs/runs/`
- what result would have shown it false
- what it does NOT cover

Check the check:

- Derive expected values from data or source, or use an independent oracle such as
  SQLite.
- A test that shares its subject's defect will agree with it.
- Break the thing once and see the test go red.
- "Nothing failed" and "nothing was checked" are different results.
- Read values back; a success message is not durability (`x64base` skill).

Keep failures and red results. Do not rewrite a dated record; add a note saying
what superseded it. When evidence weakens, lower the claim.

## 6. Datasets and tables

- Lessons use `dataset.house.*`, the LabTalk copy of My Community College. The
  original, `dataset.mcc.original`, is frozen: never edit it.
- Register a dataset in `labtalk/registries/datasets.yaml` before a lesson names it.
- House tables are rebuilt from a tracked schema and feed; the built tables are not
  committed. Steps: `labtalk/house_schema/README.md`.
- Declare the primary key and explain what the engine does with it. Do not imply
  referential integrity is enforced. Check `/docs/engine/primary-keys` for the
  current boundary.
- Store only what cannot be derived. A field nobody reads will drift.
- Prefer the project's own tools when they fit, and say so when you did not use
  them. The owner asks about this.

## 7. Registering and landing

- One record, one file, in `labtalk/registries/lessons.d/` or `proofs.d/`. The flat
  `lessons.yaml` and `proofs.yaml` are generated: never edit them. Regenerate:
  `python tools/registries/registry_fragments.py merge --write`
- A lesson lists proof ids in `proofs` and files in `related`. Test:
  `labtalk/registries/tests/test_lesson_links.py`
- Give every record a `next_gate` that a person could actually complete.
- STEM pages are generated from `labtalk/stem/LABTALK_STEM_NEEDS_V1.md`. For any
  site page, check its class in `/docs/dev/website-documentation-matrix` first and
  never hand-edit a generated or derived one.
- Landing is by pull request, through `xconnect`. The owner reviews and merges.

## 8. Outside work (prior art)

The owner asked, as a standing rule, for help collecting proofs and lessons,
informed by prior art. Open every source you cite and record whether you read all,
part or only the abstract. Give sample size and limits. Say what each item is for
here. Keep three piles apart: software evidence, outside findings, evidence from
our own learners. Collect results that disagree with us too.

## 9. Proposed, not decided

Treat these as suggestions until the owner rules, and check whether they have:

- a `prior_art.d` registry, or x64base tables for the collection. The owner agreed
  to see draft tables, not to adopt them.
- the detailed collecting method in section 8 (drafted by Claude)
- outcome and replication fields on proof records
- a "predict first" step and a named misconception as required lesson parts. Some
  lessons already use predict first; it is not a rule.
- a `@dottalk.pdlc` marker for early-stage files
- recording the pull-request queue at every merge
- "CDLE" as the academic name for the environment
- sample datasets listed as "under consideration" on the STEM pages

## 10. Advising on what comes next

Measure first: read the `next_gate` lines of the lessons and labs. Then prefer, in
this order:

1. Finish a lesson that is one gate from done.
2. Attach a real proof to a lesson that has none.
3. Turn something the project just built or broke into a lesson.
4. Start a new subject.

The engine leads and the campus follows, because the campus teaches by opening a
real system. Say when a lesson needs an engine feature that does not exist yet, and
keep it at `idea`. Recommend one option and give the reason.

Where things are explained:

| Topic | Read |
| --- | --- |
| Whole project | `/docs/getting-started/overview`, `/about/mission-vision` |
| Co-development | `/docs/dev/recursive-co-development` |
| Campus today, with dated proofs | `/products/labtalk` |
| Curriculum | `/docs/dottalk/curriculum` |
| STEM needs | `/docs/labtalk/stem` |
| History and cases | `/docs/labtalk/cases-storyboard`, `docs/cases/` |
| LabTalk manual chapter | `docs/manuals/developer/dev/dev-44-labtalk-campus-house-schema.md` |
| House words | `labtalk/ai_portal/AI_GLOSSARY_V1.md` |

Site pages can be out of date or disagree with each other. For behaviour the tree
wins, and a run beats both. Report the disagreement.

## 11. Before you hand it over

- Would the reader know what to type, what they should see, and what it means?
- Is every claim tied to a run or a source, at the right state?
- Did you say what was not tested and on which machine it was not run?
- Did you search for an existing lesson or proof, and say what you found?
- Is the next gate something a person can do?
- Report: changed, verified, not verified, still open.
