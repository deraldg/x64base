# Academic Start Here -- in-tree source V0

    status      : owner approved the five decisions, 2026-12-27; site not updated yet
    building    : building.academic_start_here
    site page   : content/docs/labtalk/academic-start.mdx (x64base-site), live since 2026-08-03
    compared    : 2026-12-22, with the site tree at commit 2ffbebd32
    owner       : member.derald

The website has an Academic Start Here page, but the tree had no source for it.
This file is that source: what the pathway claims, and what in the tree backs
each claim. Where nothing does, it says so. The page is updated from this file,
in the site's dev copy first, and the owner decides when it is published. Until
then the live page still has the old route.

## Who it is for

Educators and researchers who want to judge the Laboratory Campus quickly, and
who need to see where the evidence stops.

## The question

> Can students learn database systems more deeply when commands, data, runtime
> state, documentation, provenance and proof stay inspectable in one place?

This is a research direction. Nobody has measured learning gains, and the
project claims none. It also claims no established novelty, no finished
curriculum and no adoption by an institution.

## The route

The lesson comes first and the research agenda last, because a teacher can judge
a lesson sooner than a research plan.

| Step | What the reader does | Source in the tree | Backed? |
|---|---|---|---|
| 1 | Reviews one guided lesson | `labtalk/lessons/student/records_fields_tables_v0.md` and its lab, `labtalk/labs/database_literacy_starter/` | Yes; the site copy differs, see below |
| 2 | Compares it with a recorded run | `proof.lab.database_literacy_starter.house_run`, transcript `labtalk/proofs/runs/20261222_085535_runtime_database_literacy_starter.txt` | Yes, on Windows |
| 3 | Sees one question get different answers from five database systems | `dottalkpp/data/systems/northwind/README.md` | Yes, by the results in that README; no registered proof yet, and the x64base run was on Linux |
| 4 | Sees a lesson open from a course site | `labtalk/lti/README.md`; `20261213_103937_lti_l1_grimwood_launch.txt`, `20261213_132507_lti_l3_ags_grades_cloud.txt` and `20261213_142517_lti_l4_nrps_roster_cloud.txt` in `labtalk/proofs/runs/` | Yes, on test sites only. The launch was recorded on Windows; grade return and class progress only on a cloud test machine |
| 5 | Reads the research agenda and safeguards | None. The agenda exists only on the site (`academic-positioning.mdx`); the safeguards are in the table below | **No** |

After the route the page asks three questions and points to Suggest a Lesson.
That page has no source in the tree (`suggest-a-lesson.mdx`).

The site also links a STEM page. Its source is
`labtalk/stem/LABTALK_STEM_NEEDS_V1.md`.

## Page text

The site page takes this text. Its status table, "What Can Be Evaluated Now",
"What Still Needs Academic Work" (apart from the consent line), "Collaboration
Paths" and STEM link stay as they are.

### Central Academic Question

The Laboratory Campus asks whether students can learn database systems more
deeply when commands, data, runtime state, documentation, provenance, and proof
remain inspectable in one environment. This is a research direction. Nobody has
measured learning gains, and the project claims none.

Here is the idea in one example. List a table in stored order, then list it
through an index. The rows appear in a different order, but each keeps its
record number. The student can see that the index changed the path and moved
nothing.

### An Evaluation Path

1. **Review the guided lesson, Records, Fields, and Tables.** Judge whether a
   student with no database background could follow it. It uses a made-up college
   of 200 students and only reads data.
2. **Compare it with a recorded run.** The full lab ran from start to finish on
   Windows on December 22, 2026. The transcript shows what each command printed.
3. **See one question get different answers.** The same 27 questions were put to
   five database systems. The systems agree on 19. Each difference on the other
   eight is listed with its reason, such as letter case, dates, or rounding. This
   checks answers, not speed, and x64base has three differences of its own.
4. **See a lesson open from a course site.** A LabTalk activity can open from
   Moodle and report that a student finished it. This has run only on test Moodle
   sites with made-up accounts. It is not a hosted service. The score means
   finished or not finished. It does not measure learning.
5. **Read the research agenda and safeguards.** Do this before proposing a
   classroom evaluation or any research with people.

The transcript, the five-database files and the Moodle tool are on the
development branch, not in the public release.

### What We Would Ask You

1. Is the lesson clear to a student with no database background?
2. Where would it fit, if anywhere, in a course you know?
3. What would have to change before you would let a class use it?

The project is seeking critique, not endorsement by implication. The lessons and
labs are drafts, no instructor has reviewed them, and AI assistants wrote much of
the recent code. Reply through Suggest a Lesson.

### Changed line under What Still Needs Academic Work

- appropriate consent and institutional review for human-subjects research (not
  started);

### Links

| Step | Target |
|---|---|
| 1 | `/docs/labtalk/lesson-records-fields-tables` |
| 2 | the transcript named in the route, on GitHub `development` |
| 3 | `dottalkpp/data/systems/northwind/README.md`, on GitHub `development` |
| 4 | `/images/evidence/labtalk-lti-launch-in-moodle-evidence-20261213.png` and the grade return transcript |
| 5 | `/docs/labtalk/academic-positioning` |

## Status claims

| The site says | Source in the tree | Backed? |
|---|---|---|
| x64base engine: active beta | `README.md`, `SECURITY.md` | Yes |
| AI Portal: Alpha/Experimental | `AI_PORTAL.md`, line 26 | Yes |
| Website: alpha | `docs/maintenance/lanes/full_stack_documentation/runs/DOCFLUSH-20260722-001/website_phase/WEBSITE_ACADEMIC_CREDIBILITY_PUBLICATION_RESULT_V1.md` records the owner-approved label | Yes, as of 2026-08-03 |
| Laboratory Campus / LabTalk: alpha | No statement found. Registry rows carry their own states (`draft`, `candidate`) | **No** |

## What can be evaluated now

| The site says | Source in the tree | Backed? |
|---|---|---|
| Runtime behavior shown by source and runs | `labtalk/registries/proofs.yaml` | Yes |
| A proof-aware lesson model | `labtalk/lessons/README.md`, "Lesson Rule" and "Lesson Shape" | Yes |
| Evidence about the software kept apart from evidence about learning | Evidence tiers for software: `README.md`, `labtalk/ai_portal/AI_TIER1_SEED_V1.md` section 4. No tree document covers learning evidence | Partly |
| Lesson structure fits an introductory course | Nobody has reviewed it. `labtalk/LABTALK_EDUCATION_MAP_v0.md` maps topics and says it is not a syllabus | As a question only |

## Research safeguards

| The site says | Source in the tree | Backed? |
|---|---|---|
| Version the runtime, data and lesson together | Proof rows name the build and dataset; `labtalk/registries/datasets.yaml`. No assessment exists to version | Partly |
| Say whether a lab reads or writes | Both starter labs say so; the lesson shape does not require it | Partly |
| Use throwaway data for exercises that write | `labtalk/LABTALK_SDLC_FRAMEWORK_v0.md`, Tool Lifecycle, "Fixture mutator" | Yes |
| Collect no unneeded student information | `labtalk/lti/README.md` (opaque ids, no names, no e-mail); `labtalk/house_schema/README.md` (all people fictional) | Yes |
| Get consent and institutional review before research on people | None found; the page marks it "not started" | **No** |
| Publish limits, failed hypotheses and negative results | `labtalk/LABTALK_SDLC_FRAMEWORK_v0.md`, "Teaching-Grade Congruence Rule", keeps mistakes visible. It is about engineering, not studies | Partly |
| Label AI-written analysis and have a person review it | `labtalk/ai_portal/AI_REPORT_AUDIT_CONTRACT_V1.md` covers labels; the owner merges by pull request | Yes |

## What still needs academic work

The site lists six gaps. All six are still open: no reviewed bibliography, no
instructor review, no accessibility or prerequisite review, no classroom or
usability study, no consent process, no published negative results. The tree
holds no plan for any of them.

## Collaboration needed

The site asks for critique from database educators, computing education and
learning researchers, HCI and language researchers, writing teachers and
students. No tree document lists these needs. The intake is one e-mail address
on the site.

## Site claims with no source in the tree

1. The whole research agenda (`academic-positioning.mdx`): the research areas,
   the proposed studies, and the terms "glass-box database learning
   environment" and "Constructionist Database Learning Environment".
2. The LabTalk "alpha" label.
3. Consent and institutional review.
4. The list of collaborators wanted, and the Suggest a Lesson intake.

## Where the site and the tree differ

- **Lesson data.** The site lesson opens `STUDENTS` with `DO X64`, which is the
  original sample. The tree lesson now uses the house college. Compared
  2026-12-26: the 200 student records match in every field except e-mail, in the
  same order (`dottalkpp/data/dbf/x64/STUDENTS.dbf` against
  `labtalk/house_schema/feed/STUDENTS.psv`). Keep `DO X64` on the site for now:
  the house college is not on `main`, so a public reader could not open it.
- **Lesson evidence.** The site says the table part was never run under a
  registered proof. It has been since 2026-12-22:
  `proof.lab.database_literacy_starter.house_run`. Correct the note, and say
  that the proof used the house copy.
- **Route and timing.** The live page still starts with the research agenda and
  is headed "A 30-Minute Evaluation Path". No timing is recorded, and the lesson
  page alone says 30 to 45 minutes for a learner.
- **Evidence gallery.** The site gallery is dated July 3, 2026 and shows an
  earlier GUI. The current one is the ArcticTalk Workbench.
- **Course systems.** The live page does not mention that a lab can open from
  Moodle through LTI. Sources: `labtalk/lti/README.md`, `labtalk/lms/README.md`.
  Both describe test sandboxes, not a hosted service.

## Owner decisions, 2026-12-27

member.derald answered "go" to these five, as recommended to them:

1. This file is the source of the pathway.
2. The research agenda comes into the tree later, as a draft. Until then only its
   place in the route changes.
3. Consent and institutional review is marked "not started". There is no written
   rule yet.
4. Moodle / LTI is on the pathway, labelled as run on test sites only.
5. "30-Minute" is dropped. It can come back once a real reader has been timed.

## Next

1. Make the same changes in the site's dev copy (`academic-start.mdx`, and the
   evidence note in the lesson page). Compare with the site source first: this
   text was checked against excerpts of the live page, not the file. The owner
   reviews it there and decides when to publish.
2. Draft the research agenda's source in the tree.
