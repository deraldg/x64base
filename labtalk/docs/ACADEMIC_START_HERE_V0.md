# Academic Start Here -- in-tree source V0

    status      : draft, owner approval needed
    building    : building.academic_start_here
    site page   : content/docs/labtalk/academic-start.mdx (x64base-site), live since 2026-08-03
    compared    : 2026-12-22, with the site tree at commit 2ffbebd32
    owner       : member.derald

The website has an Academic Start Here page, but the tree had no source for it.
This file is that source: what the pathway claims, and what in the tree backs
each claim. Where nothing does, it says so. The site was not edited.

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

| Step | What the reader does | Source in the tree | Backed? |
|---|---|---|---|
| 1 | Reads the research agenda | None. The text exists only on the site (`academic-positioning.mdx`) | **No** |
| 2 | Reviews one guided lesson | `labtalk/lessons/student/records_fields_tables_v0.md` and its lab, `labtalk/labs/database_literacy_starter/` | Yes; the site copy differs, see below |
| 3 | Looks at runtime evidence | `labtalk/registries/proofs.yaml`, transcripts in `labtalk/proofs/runs/` | Partly; the site shows screenshots instead |
| 4 | Reads the research safeguards | Table below | Partly |
| 5 | Offers a review, dataset or lesson | None. The text exists only on the site (`suggest-a-lesson.mdx`) | **No** |

The site also links a STEM page. Its source is
`labtalk/stem/LABTALK_STEM_NEEDS_V1.md`.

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
| Get consent and institutional review before research on people | None found | **No** |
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
5. "A 30-Minute Evaluation Path". No timing is recorded, and the lesson page
   alone says 30 to 45 minutes for a learner.

## Where the site and the tree differ

- **Lesson data.** The site lesson opens `STUDENTS` with `DO X64`, which is the
  original sample. The tree lesson now uses the house college.
- **Lesson evidence.** The site says the table part was never run under a
  registered proof. It has been since 2026-12-22:
  `proof.lab.database_literacy_starter.house_run`.
- **Evidence gallery.** The site gallery is dated July 3, 2026 and shows an
  earlier GUI. The current one is the ArcticTalk Workbench.
- **Course systems.** The pathway does not mention that a lab can open from
  Moodle through LTI. Sources: `labtalk/lti/README.md`, `labtalk/lms/README.md`.
  Both describe local test sandboxes, not a hosted service.

## Decisions for the owner

1. Approve this file as the source of the pathway, or mark what to change.
2. Research agenda: bring the site text into the tree as a draft, or cut the
   page down to what the tree backs?
3. Consent and institutional review: adopt a written rule, or keep the line as
   "not started"?
4. Add Moodle / LTI to the pathway as a local demonstration?
5. Drop "30-Minute", or time it with a real reader?

After approval, the site page is updated from this file through the normal
website review.
